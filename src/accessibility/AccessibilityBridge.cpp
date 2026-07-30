#include "AccessibilityBridge.h"
#include "AccessibleElementFormControlInput.h"
#include "AccessibleElementFormControlSelect.h"
#include "AccessibleElementFormControlTextArea.h"
#include "AccessibleElementImage.h"
#include "AccessibleElementProgress.h"
#include "AccessibleElementSemantic.h"
#include "AccessibleElementTabSet.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Elements/ElementForm.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/StringUtilities.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <accesskit.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <utility>

#if ((defined(__linux__) || defined(__DragonFly__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)) && !defined(__ANDROID__))
	#define RMLUI_ACCESSKIT_UNIX
#endif

namespace Rml {

namespace {

String GetAccessibilityStringAttribute(const Element& element, const char* data_name, const char* aria_name)
{
	if (element.HasAttribute(data_name))
		return element.GetAttribute<String>(data_name, "");
	return element.GetAttribute<String>(aria_name, "");
}

bool GetAccessibilityBoolAttribute(const Element& element, const char* data_name, const char* aria_name, bool fallback)
{
	if (element.HasAttribute(data_name))
		return element.GetAttribute<bool>(data_name, fallback);
	if (element.HasAttribute(aria_name))
		return element.GetAttribute<bool>(aria_name, fallback);
	return fallback;
}

bool IsAccessibilityHidden(const Element& element)
{
	return element.GetAttribute<bool>("data-a11y-hidden", false) || element.GetAttribute<bool>("aria-hidden", false);
}

constexpr std::size_t invalid_relation_slot = std::numeric_limits<std::size_t>::max();

int GetNumAccessibilityChildren(const Element& element)
{
	// RmlUi's select popup is a non-DOM implementation child. It still represents
	// the control's accessible options, unlike the implementation children of most controls.
	return element.GetNumChildren(element.GetTagName() == "select");
}

bool IsLabelableElement(const Element& element)
{
	const String& tag = element.GetTagName();
	return tag == "button" || tag == "input" || tag == "textarea" || tag == "progress" || tag == "progressbar" ||
		tag == "select";
}

Element* FindFirstLabelableDescendant(Element& element)
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (child && IsLabelableElement(*child))
			return child;
		if (child)
		{
			if (Element* result = FindFirstLabelableDescendant(*child))
				return result;
		}
	}
	return nullptr;
}

Element* GetRadioGroupScope(ElementFormControlInput& input)
{
	Element* ancestor = input.GetParentNode();
	while (ancestor && !rmlui_dynamic_cast<ElementForm*>(ancestor))
		ancestor = ancestor->GetParentNode();
	return ancestor ? ancestor : input.GetOwnerDocument();
}

bool IsSingleLineTextInputRole(const String& role)
{
	return role == "text-input" || role == "password-input";
}

bool IsTextInputRole(const String& role)
{
	return IsSingleLineTextInputRole(role) || role == "multiline-text-input";
}

bool IsDocumentTextRole(const String& role)
{
	return role == "heading" || role == "paragraph" || role == "tab" || role == "tab-panel" ||
		role == "status" || role == "alert";
}

String GetAccessibleTextValue(const ElementFormControlInput& input)
{
	const String& value = input.GetValue();
	if (input.GetAttribute<String>("type", "text") != "password")
		return value;

	// Password input uses AccessKit's password role, but some AT-SPI clients
	// still expose the text-run value. Preserve its character count and UTF-8
	// boundaries while ensuring that the underlying password is never exported.
	String obscured_value;
	const char* character = value.data();
	const char* const end = character + value.size();
	while (character != end)
	{
		obscured_value.push_back('*');
		character = StringUtilities::SeekForwardUTF8(character + 1, end);
	}
	return obscured_value;
}

template <typename TextControl>
bool ReplaceSelectedText(TextControl& control, StringView replacement)
{
	if (control.IsDisabled() || !control.Focus(true))
		return false;

	int selection_start = 0;
	int selection_end = 0;
	control.GetSelection(&selection_start, &selection_end, nullptr);
	if (selection_start > selection_end)
		std::swap(selection_start, selection_end);

	const String value = control.GetValue();
	const int start_byte = StringUtilities::ConvertCharacterOffsetToByteOffset(value, selection_start);
	const int end_byte = StringUtilities::ConvertCharacterOffsetToByteOffset(value, selection_end);
	String updated_value = value;
	updated_value.replace(static_cast<size_t>(start_byte), static_cast<size_t>(end_byte - start_byte), replacement.begin(), replacement.size());
	control.SetValue(updated_value);
	const int caret_position = selection_start + static_cast<int>(StringUtilities::LengthUTF8(replacement));
	control.SetSelectionRange(caret_position, caret_position);
	return true;
}

template <typename TextControl>
bool SetTextSelection(TextControl& control, std::size_t anchor, std::size_t focus)
{
	if (control.IsDisabled() || !control.Focus(true))
		return false;

	const std::size_t start = std::min(anchor, focus);
	const std::size_t end = std::max(anchor, focus);
	control.SetSelectionRange(static_cast<int>(start), static_cast<int>(end));
	return true;
}

bool ConvertTextRunOffsetToTextAreaOffset(
	ElementFormControlTextArea& text_area, const ElementAccessibilityState& state,
	AccessibilityNodeId node_id, std::size_t run_offset, std::size_t& result)
{
	const String& value = text_area.GetValue();
	const std::size_t character_count = StringUtilities::LengthUTF8(value);
	// Some AT-SPI implementations address the text container itself rather than
	// the text run containing the position. In that case the offset is already
	// relative to the complete textarea value.
	if (node_id == state.GetNodeId() || node_id == 0)
	{
		result = std::min(run_offset, character_count);
		return true;
	}
	const auto& text_run_node_ids = state.GetTextRunNodeIds();
	const auto iterator = std::find(text_run_node_ids.begin(), text_run_node_ids.end(), node_id);
	if (iterator == text_run_node_ids.end())
		return false;

	const std::size_t line_index = std::size_t(iterator - text_run_node_ids.begin());
	std::size_t current_line = 0;
	std::size_t current_offset = 0;
	const char* character = value.data();
	const char* const end = character + value.size();
	while (character != end && current_line < line_index)
	{
		const char* next = StringUtilities::SeekForwardUTF8(character + 1, end);
		++current_offset;
		if (*character == '\n')
			++current_line;
		character = next;
	}
	// A non-newline-terminated document has a final empty text run so that
	// AccessKit can represent the document-end position. Its offset is the
	// textarea's character count, despite there being no characters in the run.
	if (character == end && current_line + 1 == line_index && !value.empty() && value.back() != '\n')
	{
		result = character_count;
		return true;
	}
	if (current_line != line_index)
		return false;
	result = std::min(current_offset + run_offset, character_count);
	return true;
}

accesskit_role ToAccessKitRole(const String& role)
{
	if (role == "document")
		return ACCESSKIT_ROLE_DOCUMENT;
	if (role == "application")
		return ACCESSKIT_ROLE_APPLICATION;
	if (role == "heading")
		return ACCESSKIT_ROLE_HEADING;
	if (role == "image")
		return ACCESSKIT_ROLE_IMAGE;
	if (role == "link")
		return ACCESSKIT_ROLE_LINK;
	if (role == "list")
		return ACCESSKIT_ROLE_LIST;
	if (role == "list-item")
		return ACCESSKIT_ROLE_LIST_ITEM;
	if (role == "separator")
		return ACCESSKIT_ROLE_SPLITTER;
	if (role == "group")
		return ACCESSKIT_ROLE_GROUP;
	if (role == "legend")
		return ACCESSKIT_ROLE_LEGEND;
	if (role == "table")
		return ACCESSKIT_ROLE_TABLE;
	if (role == "caption")
		return ACCESSKIT_ROLE_CAPTION;
	if (role == "row")
		return ACCESSKIT_ROLE_ROW;
	if (role == "cell")
		return ACCESSKIT_ROLE_CELL;
	if (role == "row-header")
		return ACCESSKIT_ROLE_ROW_HEADER;
	if (role == "column-header")
		return ACCESSKIT_ROLE_COLUMN_HEADER;
	if (role == "row-group")
		return ACCESSKIT_ROLE_ROW_GROUP;
	if (role == "main")
		return ACCESSKIT_ROLE_MAIN;
	if (role == "navigation")
		return ACCESSKIT_ROLE_NAVIGATION;
	if (role == "section")
		return ACCESSKIT_ROLE_SECTION;
	if (role == "article")
		return ACCESSKIT_ROLE_ARTICLE;
	if (role == "complementary")
		return ACCESSKIT_ROLE_COMPLEMENTARY;
	if (role == "header")
		return ACCESSKIT_ROLE_HEADER;
	if (role == "footer")
		return ACCESSKIT_ROLE_FOOTER;
	if (role == "figure")
		return ACCESSKIT_ROLE_FIGURE;
	if (role == "figure-caption")
		return ACCESSKIT_ROLE_FIGURE_CAPTION;
	if (role == "form")
		return ACCESSKIT_ROLE_FORM;
	if (role == "menu")
		return ACCESSKIT_ROLE_MENU;
	if (role == "menu-item")
		return ACCESSKIT_ROLE_MENU_ITEM;
	if (role == "description-list")
		return ACCESSKIT_ROLE_DESCRIPTION_LIST;
	if (role == "disclosure-triangle")
		return ACCESSKIT_ROLE_DISCLOSURE_TRIANGLE;
	if (role == "paragraph")
		return ACCESSKIT_ROLE_PARAGRAPH;
	if (role == "button")
		return ACCESSKIT_ROLE_BUTTON;
	if (role == "checkbox")
		return ACCESSKIT_ROLE_CHECK_BOX;
	if (role == "radio-button")
		return ACCESSKIT_ROLE_RADIO_BUTTON;
	if (role == "radio-group")
		return ACCESSKIT_ROLE_RADIO_GROUP;
	if (role == "slider")
		return ACCESSKIT_ROLE_SLIDER;
	if (role == "progress-indicator")
		return ACCESSKIT_ROLE_PROGRESS_INDICATOR;
	if (role == "text-input")
		return ACCESSKIT_ROLE_TEXT_INPUT;
	if (role == "password-input")
		return ACCESSKIT_ROLE_PASSWORD_INPUT;
	if (role == "multiline-text-input")
		return ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT;
	if (role == "text-run")
		return ACCESSKIT_ROLE_TEXT_RUN;
	if (role == "status")
		return ACCESSKIT_ROLE_STATUS;
	if (role == "alert")
		return ACCESSKIT_ROLE_ALERT;
	if (role == "combo-box")
		return ACCESSKIT_ROLE_COMBO_BOX;
	if (role == "menu-list-popup")
		return ACCESSKIT_ROLE_MENU_LIST_POPUP;
	if (role == "menu-list-option")
		return ACCESSKIT_ROLE_MENU_LIST_OPTION;
	if (role == "tab")
		return ACCESSKIT_ROLE_TAB;
	if (role == "tab-list")
		return ACCESSKIT_ROLE_TAB_LIST;
	if (role == "tab-panel")
		return ACCESSKIT_ROLE_TAB_PANEL;

	return ACCESSKIT_ROLE_GENERIC_CONTAINER;
}

} // namespace

AccessibilityRelationSource::AccessibilityRelationSource(Element& source_element) : element(source_element.GetObserverPtr()) {}

ElementAccessibilityState* DocumentAccessibilityState::FindElementState(Element& element)
{
	const auto iterator = element_states.find(&element);
	return iterator != element_states.end() ? iterator->second : nullptr;
}

const ElementAccessibilityState* DocumentAccessibilityState::FindElementState(const Element& element) const
{
	const auto iterator = element_states.find(const_cast<Element*>(&element));
	return iterator != element_states.end() ? iterator->second : nullptr;
}

Detail::ContextAccessibilityState::ContextAccessibilityState(
	AccessibilityBridge& owner_bridge, Context& owner_context, AccessibilityNodeId root_node_id) :
	bridge(owner_bridge), context(owner_context), public_interface(*this), window_node_id(root_node_id),
	focused_node_id(root_node_id)
{}

Detail::ContextAccessibilityState::~ContextAccessibilityState()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_free(accesskit_adapter);
#endif
}

void Detail::ContextAccessibilityState::QueueDirtyElement(ElementAccessibilityState& state)
{
	if (state.dirty_link.previous_next)
		return;

	state.dirty_link.next = dirty_head;
	if (dirty_head)
		dirty_head->dirty_link.previous_next = &state.dirty_link.next;
	dirty_head = &state;
	state.dirty_link.previous_next = &dirty_head;
}

void Detail::ContextAccessibilityState::RemoveDirtyElement(ElementAccessibilityState& state)
{
	if (!state.dirty_link.previous_next)
		return;

	*state.dirty_link.previous_next = state.dirty_link.next;
	if (state.dirty_link.next)
		state.dirty_link.next->dirty_link.previous_next = state.dirty_link.previous_next;

	state.dirty_link.previous_next = nullptr;
	state.dirty_link.next = nullptr;
}

Context& AccessibilityContext::GetContext() const
{
	return state->context;
}

void AccessibilityContext::SetWindowFocus(bool focused)
{
	state->bridge.SetWindowFocus(*state, focused);
}

bool AccessibilityContext::IsActive() const
{
	return state->accesskit_active.load();
}

bool AccessibilityContext::Announce(StringView message, AccessibilityAnnouncementPriority priority)
{
	return state->bridge.Announce(*state, message, priority);
}

bool AccessibilityContext::ProcessPendingActions()
{
	return state->bridge.ProcessPendingActions(*state);
}

void AccessibilityContext::Update()
{
	state->bridge.Update(*state);
}

AccessibilityBridge::AccessibilityBridge(AccessibilityWakeCallback new_wake_callback) :
	wake_callback(std::move(new_wake_callback))
{
	RegisterElement<AccessibleElement>("*");
	RegisterElement<AccessibleElementDocument>("body");
	RegisterElement<AccessibleElementFormControlInput>("input");
	RegisterElement<AccessibleElementFormControlSelect>("select");
	RegisterElement<AccessibleElementFormControlTextArea>("textarea");
	RegisterElement<AccessibleElementImage>("img");
	RegisterElement<AccessibleElementProgress>("progress");
	RegisterElement<AccessibleElementProgress>("progressbar");
	RegisterElement<AccessibleElementTabSet>("tabset");
	RegisterPlugin(this);
}

AccessibilityBridge::~AccessibilityBridge()
{
	UnregisterPlugin(this);
	RestoreRegisteredElementInstancers();
	DetachAllContexts();
}

void AccessibilityBridge::RegisterElementInstancer(const String& tag, ElementInstancer& instancer)
{
	const String normalized_tag = StringUtilities::ToLower(tag);
	const auto existing = std::find_if(element_instancer_registrations.begin(), element_instancer_registrations.end(),
		[&normalized_tag](const RegisteredElementInstancer& registration) { return registration.tag == normalized_tag; });
	if (existing == element_instancer_registrations.end())
		element_instancer_registrations.push_back({normalized_tag, Factory::GetElementInstancer(normalized_tag)});
	Factory::RegisterElementInstancer(tag, &instancer);
}

void AccessibilityBridge::RestoreRegisteredElementInstancers()
{
	if (element_instancers_restored)
		return;
	for (auto iterator = element_instancer_registrations.rbegin(); iterator != element_instancer_registrations.rend(); ++iterator)
		Factory::RegisterElementInstancer(iterator->tag, iterator->previous);
	element_instancers_restored = true;
}

void AccessibilityBridge::RegisterStandardElementSemantics()
{
	RegisterElement<AccessibleElementLink>("a");
	RegisterElement<AccessibleElementList>("ul");
	RegisterElement<AccessibleElementList>("ol");
	RegisterElement<AccessibleElementListItem>("li");
	RegisterElement<AccessibleElementSeparator>("hr");
	RegisterElement<AccessibleElementFieldSet>("fieldset");
	RegisterElement<AccessibleElementLegend>("legend");
	RegisterElement<AccessibleElementTable>("table");
	RegisterElement<AccessibleElementTableCaption>("caption");
	RegisterElement<AccessibleElementTableRow>("tr");
	RegisterElement<AccessibleElementTableCell>("td");
	RegisterElement<AccessibleElementTableHeaderCell>("th");
	RegisterElement<AccessibleElementTableRowGroup>("thead");
	RegisterElement<AccessibleElementTableRowGroup>("tbody");
	RegisterElement<AccessibleElementTableRowGroup>("tfoot");
	RegisterElement<AccessibleElementMain>("main");
	RegisterElement<AccessibleElementNavigation>("nav");
	RegisterElement<AccessibleElementSection>("section");
	RegisterElement<AccessibleElementArticle>("article");
	RegisterElement<AccessibleElementAside>("aside");
	RegisterElement<AccessibleElementHeader>("header");
	RegisterElement<AccessibleElementFooter>("footer");
	RegisterElement<AccessibleElementFigure>("figure");
	RegisterElement<AccessibleElementFigureCaption>("figcaption");
	RegisterElement<AccessibleElementForm>("form");
	RegisterElement<AccessibleElementMenu>("menu");
	RegisterElement<AccessibleElementMenuItem>("menuitem");
	RegisterElement<AccessibleElementDescriptionList>("dl");
	RegisterElement<AccessibleElementDescriptionTerm>("dt");
	RegisterElement<AccessibleElementDescriptionDetails>("dd");
	RegisterElement<AccessibleElementDisclosure>("summary");
}

AccessibilityBridge::ContextState* AccessibilityBridge::GetContextState(Context& context)
{
	const auto iterator = context_states.find(&context);
	return iterator != context_states.end() ? &iterator->second : nullptr;
}

const AccessibilityBridge::ContextState* AccessibilityBridge::GetContextState(const Context& context) const
{
	const auto iterator = context_states.find(const_cast<Context*>(&context));
	return iterator != context_states.end() ? &iterator->second : nullptr;
}

AccessibilityBridge::ContextState* AccessibilityBridge::GetContextState(const Element& element) const
{
	ElementDocument* document = element.GetOwnerDocument();
	if (!document)
		return nullptr;
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(document);
	return accessible_document ? accessible_document->GetDocumentAccessibilityState().context_state : nullptr;
}

AccessibilityContext* AccessibilityBridge::GetAccessibilityContext(Context& context)
{
	ContextState* context_state = GetContextState(context);
	return context_state ? &context_state->public_interface : nullptr;
}

const AccessibilityContext* AccessibilityBridge::GetAccessibilityContext(const Context& context) const
{
	const ContextState* context_state = GetContextState(context);
	return context_state ? &context_state->public_interface : nullptr;
}

bool AccessibilityBridge::IsActive() const
{
	return std::any_of(context_states.begin(), context_states.end(),
		[](const auto& item) { return item.second.accesskit_active.load(); });
}

void AccessibilityBridge::OnContextCreate(Context* context)
{
	if (!context)
		return;
	auto [iterator, inserted] = context_states.try_emplace(context, *this, *context, next_node_id++);
	if (inserted)
		InitialiseAccessKit(iterator->second);
}

void AccessibilityBridge::OnContextDestroy(Context* context)
{
	if (!context)
		return;
	const auto iterator = context_states.find(context);
	if (iterator == context_states.end())
		return;

	ContextState& context_state = iterator->second;
	while (!context_state.documents.empty())
	{
		auto* document = rmlui_dynamic_cast<ElementDocument*>(context_state.documents.back().get());
		if (!document)
		{
			context_state.documents.pop_back();
			continue;
		}
		RemoveDocument(*document);
	}
	while (context_state.dirty_head)
		RemoveDirtyElement(*context_state.dirty_head);
	context_states.erase(iterator);
}

void AccessibilityBridge::AddDocument(ElementDocument& new_document)
{
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(&new_document);
	if (!accessible_document)
	{
		Log::Message(Log::LT_WARNING,
			"AccessibilityBridge ignored document '%s': document class must derive from AccessibleElementDocument.",
			new_document.GetSourceURL().c_str());
		return;
	}

	Context* context = new_document.GetContext();
	ContextState* context_state = context ? GetContextState(*context) : nullptr;
	if (!context_state)
	{
		Log::Message(Log::LT_WARNING,
			"AccessibilityBridge ignored document '%s': its RmlUi context is not tracked.",
			new_document.GetSourceURL().c_str());
		return;
	}

	const auto existing = std::find_if(context_state->documents.begin(), context_state->documents.end(),
		[accessible_document](const ObserverPtr<Element>& item) { return item == accessible_document; });
	if (existing != context_state->documents.end())
		return;

	context_state->documents.push_back(accessible_document->GetObserverPtr());
	DocumentAccessibilityState& document_state = accessible_document->GetDocumentAccessibilityState();
	document_state.context_state = context_state;
	document_state.observed_title = new_document.GetTitle();
	BindSubtree(new_document);
	document_state.accessibility_relations_dirty = true;
	document_state.radio_groups_dirty = true;
}

void AccessibilityBridge::RemoveDocument(ElementDocument& removed_document)
{
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(&removed_document);
	if (!accessible_document)
		return;
	DocumentAccessibilityState& document_state = accessible_document->GetDocumentAccessibilityState();
	ContextState* context_state = document_state.context_state;
	if (!context_state)
		return;

	const auto item = std::find_if(context_state->documents.begin(), context_state->documents.end(),
		[&removed_document](const ObserverPtr<Element>& candidate) {
			return candidate == &removed_document;
		});
	if (item == context_state->documents.end())
		return;

	context_state->documents.erase(item);
	DetachDocument(*accessible_document);
	document_state.context_state = nullptr;
}

void AccessibilityBridge::OnDocumentLoad(ElementDocument* loaded_document)
{
	if (loaded_document)
		AddDocument(*loaded_document);
}

void AccessibilityBridge::OnDocumentUnload(ElementDocument* unloaded_document)
{
	if (unloaded_document)
		RemoveDocument(*unloaded_document);
}

int AccessibilityBridge::GetEventClasses()
{
	return Plugin::EVT_BASIC | Plugin::EVT_DOCUMENT | Plugin::EVT_ELEMENT;
}

void AccessibilityBridge::OnElementDestroy(Element* destroyed_element)
{
	RemoveAccessibilityRelationSource(destroyed_element, true);
}

void AccessibilityBridge::OnShutdown()
{
	RestoreRegisteredElementInstancers();
	DetachAllContexts();
}

void AccessibilityBridge::DetachAllContexts()
{
	for (auto& [context, context_state] : context_states)
	{
		(void)context;
		while (!context_state.documents.empty())
		{
			auto* accessible_document =
				rmlui_dynamic_cast<AccessibleElementDocument*>(context_state.documents.back().get());
			context_state.documents.pop_back();
			if (accessible_document)
			{
				DetachDocument(*accessible_document);
				accessible_document->GetDocumentAccessibilityState().context_state = nullptr;
			}
		}
	}
	context_states.clear();
}

void AccessibilityBridge::SetWindowFocus(ContextState& context_state, bool is_focused)
{
	context_state.window_focused = is_focused;

#if defined(RMLUI_ACCESSKIT_UNIX)
	if (context_state.accesskit_adapter)
		accesskit_unix_adapter_update_window_focus_state(context_state.accesskit_adapter, is_focused);
#endif
}

bool AccessibilityBridge::Announce(
	ContextState& context_state, StringView message, AccessibilityAnnouncementPriority priority)
{
	if (message.empty())
		return false;

#if defined(RMLUI_ACCESSKIT_UNIX)
	InitialiseAccessKit(context_state);
	{
		const std::lock_guard lock(context_state.snapshot_mutex);
		context_state.pending_direct_announcement = DirectAnnouncement{next_node_id++, message, priority};
		context_state.direct_announcement_update_built = false;
	}

	PublishAccessKitUpdate(context_state);

	bool submitted = false;
	{
		const std::lock_guard lock(context_state.snapshot_mutex);
		submitted = context_state.direct_announcement_update_built;
		context_state.pending_direct_announcement.reset();
		context_state.direct_announcement_update_built = false;
	}

	const int log_message_length = static_cast<int>(
		std::min(message.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
	Log::Message(Log::LT_INFO, "Accessibility direct announcement (%s, submitted=%s): \"%.*s\"",
		priority == AccessibilityAnnouncementPriority::Assertive ? "assertive" : "polite", submitted ? "true" : "false",
		log_message_length, message.begin());
	return submitted;
#else
	(void)priority;
	return false;
#endif
}

bool AccessibilityBridge::ProcessPendingActions(ContextState& context_state)
{
	{
		const std::lock_guard lock(context_state.pending_action_mutex);
		RMLUI_ASSERT(context_state.processing_actions.empty());
		context_state.processing_actions.swap(context_state.pending_actions);
	}

	bool handled_action = false;
	for (const PendingAction& action : context_state.processing_actions)
	{
		Element* target = nullptr;
		for (const ObserverPtr<Element>& document : context_state.documents)
		{
			if (document)
				target = FindElementByNodeId(*document.get(), action.target);
			if (target)
				break;
		}
		if (!target || !IsElementIncludedInAccessibilityTree(*target))
			continue;

		switch (action.type)
		{
		case PendingActionType::Focus:
			handled_action |= target->Focus(true);
			break;
		case PendingActionType::Click:
			if (GetAccessibilityRole(*target) == "disclosure-triangle")
			{
				if (Element* details = target->GetParentNode())
				{
					if (details->HasAttribute("open"))
						details->RemoveAttribute("open");
					else
						details->SetAttribute("open", true);
					handled_action = true;
				}
			}
			else
			{
				target->Click();
				handled_action = true;
			}
			break;
		case PendingActionType::Expand:
			if (auto* select = rmlui_dynamic_cast<ElementFormControlSelect*>(target); select && !select->IsDisabled())
			{
				select->ShowSelectBox();
				handled_action = true;
			}
			else if (GetAccessibilityRole(*target) == "disclosure-triangle")
			{
				if (Element* details = target->GetParentNode())
				{
					details->SetAttribute("open", true);
					handled_action = true;
				}
			}
			break;
		case PendingActionType::Collapse:
			if (auto* select = rmlui_dynamic_cast<ElementFormControlSelect*>(target); select && !select->IsDisabled())
			{
				select->HideSelectBox();
				handled_action = true;
			}
			else if (GetAccessibilityRole(*target) == "disclosure-triangle")
			{
				if (Element* details = target->GetParentNode())
				{
					details->RemoveAttribute("open");
					handled_action = true;
				}
			}
			break;
		case PendingActionType::Decrement:
		case PendingActionType::Increment:
		case PendingActionType::SetValue:
			if (auto* input = rmlui_dynamic_cast<ElementFormControlInput*>(target);
				input && input->GetAttribute<String>("type", "text") == "range" && !input->IsDisabled())
			{
				double new_value = action.numeric_value;
				if (action.type != PendingActionType::SetValue)
				{
					const double value = input->GetAttribute<float>("value", 0.f);
					double step = input->GetAttribute<float>("step", 1.f);
					if (step == 0)
						step = 1;
					new_value = value + (action.type == PendingActionType::Increment ? step : -step);
				}

				if (std::isfinite(new_value))
				{
					input->SetValue(CreateString("%.9g", new_value));
					handled_action = true;
				}
			}
			break;
		case PendingActionType::ReplaceSelectedText:
			if (auto* input = rmlui_dynamic_cast<ElementFormControlInput*>(target))
				handled_action = ReplaceSelectedText(*input, action.text);
			else if (auto* text_area = rmlui_dynamic_cast<ElementFormControlTextArea*>(target))
				handled_action = ReplaceSelectedText(*text_area, action.text);
			break;
		case PendingActionType::SetTextSelection:
			if (auto* input = rmlui_dynamic_cast<ElementFormControlInput*>(target))
			{
				int native_anchor = 0;
				int native_focus = 0;
				input->GetSelection(&native_anchor, &native_focus, nullptr);
				handled_action = SetTextSelection(*input, action.selection_anchor, action.selection_focus);
				if (handled_action)
				{
					if (ElementAccessibilityState* state = GetElementAccessibilityState(input))
					{
						state->SetTextSelectionOverride(static_cast<int>(action.selection_anchor),
							static_cast<int>(action.selection_focus), native_anchor, native_focus);
						state->MarkDirty(AccessibilityDirtyFlag::Semantics);
					}
				}
			}
			else if (auto* text_area = rmlui_dynamic_cast<ElementFormControlTextArea*>(target))
			{
				int native_anchor = 0;
				int native_focus = 0;
				text_area->GetSelection(&native_anchor, &native_focus, nullptr);
				std::size_t anchor = 0;
				std::size_t focus = 0;
				ElementAccessibilityState* text_state = GetElementAccessibilityState(text_area);
				const bool anchor_valid = text_state && ConvertTextRunOffsetToTextAreaOffset(
					*text_area, *text_state, action.selection_anchor_node, action.selection_anchor, anchor);
				const bool focus_valid = text_state && ConvertTextRunOffsetToTextAreaOffset(
					*text_area, *text_state, action.selection_focus_node, action.selection_focus, focus);
				if (anchor_valid && focus_valid)
					handled_action = SetTextSelection(*text_area, anchor, focus);
				if (handled_action)
				{
					if (text_state)
					{
						text_state->SetTextSelectionOverride(static_cast<int>(anchor), static_cast<int>(focus),
							native_anchor, native_focus);
						text_state->MarkDirty(AccessibilityDirtyFlag::Semantics);
					}
				}
			}
			break;
		}
	}

	context_state.processing_actions.clear();
	return handled_action;
}

void AccessibilityBridge::Update(ContextState& context_state)
{
	std::vector<Element*> affected_elements;
	std::vector<AccessibilityNodeId> inaccessible_node_ids;
	if (context_state.documents.empty())
		return;

	for (const ObserverPtr<Element>& document : context_state.documents)
	{
		auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(document.get());
		if (!accessible_document)
			continue;
		DocumentAccessibilityState& document_state = accessible_document->GetDocumentAccessibilityState();

		if (document_state.observed_title != accessible_document->GetTitle())
		{
			document_state.observed_title = accessible_document->GetTitle();
			if (ElementAccessibilityState* state = GetElementAccessibilityState(accessible_document))
				QueueDirtyElement(*state, AccessibilityDirtyFlag::Semantics);
		}

		if (accessible_document->GetPresentationMode() == AccessibilityPresentationMode::Document)
		{
			for (ElementAccessibilityState* state : document_state.bound_elements)
			{
				if (state && IsDocumentTextRole(GetAccessibilityRole(state->element)) &&
					state->document_text_run_node_id == 0)
				state->document_text_run_node_id = next_node_id++;
			}
		}

		++document_state.relation_propagation_generation;
		if (document_state.relation_propagation_generation == 0)
		{
			document_state.relation_propagation_generation = 1;
			for (auto& [element, source] : document_state.relation_sources)
			{
				(void)element;
				source.propagation_generation = 0;
			}
		}

		if (document_state.accessibility_relations_dirty)
			accessible_document->RebuildAccessibilityRelations();
		if (document_state.radio_groups_dirty)
		{
			for (ElementAccessibilityState* state : document_state.bound_elements)
			{
				if (state && GetAccessibilityRole(state->element) == "radio-button")
					QueueDirtyElement(*state, AccessibilityDirtyFlag::Semantics);
			}
			document_state.radio_groups_dirty = false;
		}

		accessible_document->CollectChangedTextElements(affected_elements);
	}

	while (context_state.dirty_head)
	{
		ElementAccessibilityState& state = *context_state.dirty_head;
		const AccessibilityDirtyFlag dirty_flags = state.dirty_flags;
		RemoveDirtyElement(state);
		state.dirty_flags = AccessibilityDirtyFlag::None;

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Presentation))
		{
			// AT-SPI (and some other consumers) cache the interfaces exposed by
			// an object path. Replace the document node when its presentation
			// role changes so Document mode gets a fresh Text interface.
			context_state.removed_node_ids.push_back(state.node_id);
			state.node_id = next_node_id++;
			if (DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(state.element))
			{
				for (ElementAccessibilityState* bound_state : document_state->bound_elements)
					if (bound_state)
						AddAffectedElement(affected_elements, &bound_state->element);
			}
		}

		if (HasAnyAccessibilityDirtyFlag(
				dirty_flags, AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree))
		{
			InvalidateAccessibilityDependents(
				state.element, HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Subtree));
		}

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Children))
			AddAffectedElement(affected_elements, FindAccessibleAncestor(&state.element));

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Subtree))
		{
			AddAffectedElement(affected_elements, FindAccessibleAncestor(state.element.GetParentNode()));
			ReconcileAccessibleSubtree(state.element, affected_elements, inaccessible_node_ids);
		}

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Semantics) &&
			!IsElementIncludedInAccessibilityTree(state.element))
		{
			inaccessible_node_ids.push_back(state.node_id);
			for (const AccessibilityNodeId text_run_node_id : state.text_run_node_ids)
				inaccessible_node_ids.push_back(text_run_node_id);
			if (state.document_text_run_node_id != 0)
				inaccessible_node_ids.push_back(state.document_text_run_node_id);
		}
	}

	std::sort(affected_elements.begin(), affected_elements.end(), std::less<>{});
	affected_elements.erase(std::unique(affected_elements.begin(), affected_elements.end()), affected_elements.end());

	bool tree_changed = false;
	{
		const std::lock_guard lock(context_state.snapshot_mutex);
		for (const AccessibilityNodeId node_id : context_state.removed_node_ids)
			tree_changed |= RemoveNodeSnapshot(context_state, node_id);
		context_state.removed_node_ids.clear();

		for (const AccessibilityNodeId node_id : inaccessible_node_ids)
			tree_changed |= RemoveNodeSnapshot(context_state, node_id);

		context_state.pending_node_update_ids.clear();
		for (Element* element : affected_elements)
			tree_changed |= UpdateElementSnapshots(*element, context_state.pending_node_update_ids);
		for (const ObserverPtr<Element>& document : context_state.documents)
		{
			if (auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(document.get()))
				tree_changed |= accessible_document->CollectChangedGeometry(context_state.pending_node_update_ids);
		}
		context_state.document_node_ids = CollectVisibleDocumentNodeIds(context_state);
		tree_changed |= context_state.document_node_ids != context_state.published_document_node_ids;

		if (tree_changed)
			LogUpdate(context_state, context_state.pending_node_update_ids);
	}

	const bool focus_changed = UpdateFocusedNodeId(context_state);
	InitialiseAccessKit(context_state);
	if (tree_changed || focus_changed)
		PublishAccessKitUpdate(context_state);
	{
		const std::lock_guard lock(context_state.snapshot_mutex);
		context_state.pending_node_update_ids.clear();
	}
}

void AccessibilityBridge::BindSubtree(Element& element)
{
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(element);
	if (!document_state)
		return;
	document_state->accessibility_relations_dirty = true;
	document_state->radio_groups_dirty = true;

	if (auto* text_element = rmlui_dynamic_cast<ElementText*>(&element))
		TrackTextElement(*text_element);

	if (ElementAccessibilityState* state = GetElementAccessibilityState(&element))
		BindElement(*state);

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
		BindSubtree(*element.GetChild(i));
}

void AccessibilityBridge::UnbindSubtree(Element& element)
{
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(element);
	if (document_state)
	{
		document_state->accessibility_relations_dirty = true;
		document_state->radio_groups_dirty = true;
	}
	RemoveAccessibilityRelationSource(&element, true);

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
		UnbindSubtree(*element.GetChild(i));

	if (auto* text_element = rmlui_dynamic_cast<ElementText*>(&element))
		UntrackTextElement(*text_element);

	if (ElementAccessibilityState* state = GetElementAccessibilityState(&element))
		UnbindElement(*state);
}

void AccessibilityBridge::DetachDocument(AccessibleElementDocument& accessible_document)
{
	DocumentAccessibilityState& document_state = accessible_document.GetDocumentAccessibilityState();
	ContextState* context_state = document_state.context_state;
	if (!context_state)
		return;

	accessible_document.ClearAccessibilityRelations();

	UnbindSubtree(accessible_document);
	document_state.accessibility_relations_dirty = false;
	document_state.radio_groups_dirty = false;
	document_state.observed_title.clear();
	RMLUI_ASSERT(document_state.bound_elements.empty());
	RMLUI_ASSERT(document_state.tracked_text_elements.empty());
	RMLUI_ASSERT(document_state.relation_sources.empty());

	bool tree_changed = false;
	{
		const std::lock_guard lock(context_state->snapshot_mutex);
		for (const AccessibilityNodeId node_id : context_state->removed_node_ids)
			tree_changed |= RemoveNodeSnapshot(*context_state, node_id);
		context_state->removed_node_ids.clear();
		context_state->document_node_ids = CollectVisibleDocumentNodeIds(*context_state);
		tree_changed |= context_state->document_node_ids != context_state->published_document_node_ids;
	}
	const bool focus_changed = UpdateFocusedNodeId(*context_state);
	if (tree_changed || focus_changed)
		PublishAccessKitUpdate(*context_state);
	{
		const std::lock_guard lock(context_state->snapshot_mutex);
		context_state->pending_node_update_ids.clear();
	}

	{
		const std::lock_guard lock(context_state->pending_action_mutex);
		std::erase_if(context_state->pending_actions, [this, context_state](const PendingAction& action) {
			return FindNodeSnapshot(*context_state, action.target) == nullptr;
		});
	}
}

ElementAccessibilityState* AccessibilityBridge::GetElementAccessibilityState(Element* element) const
{
	if (!element)
		return nullptr;

	auto get_state = [](AccessibleElementSupport& support) {
		return &support.GetAccessibilityState();
	};

	if (auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(element))
		return get_state(*accessible_document);
	if (auto* accessible_input = rmlui_dynamic_cast<AccessibleElementFormControlInput*>(element))
		return get_state(*accessible_input);
	if (auto* accessible_select = rmlui_dynamic_cast<AccessibleElementFormControlSelect*>(element))
		return get_state(*accessible_select);
	if (auto* accessible_text_area = rmlui_dynamic_cast<AccessibleElementFormControlTextArea*>(element))
		return get_state(*accessible_text_area);
	if (auto* accessible_image = rmlui_dynamic_cast<AccessibleElementImage*>(element))
		return get_state(*accessible_image);
	if (auto* accessible_progress = rmlui_dynamic_cast<AccessibleElementProgress*>(element))
		return get_state(*accessible_progress);
	if (auto* accessible_tab_set = rmlui_dynamic_cast<AccessibleElementTabSet*>(element))
		return get_state(*accessible_tab_set);
	if (auto* accessible_form = rmlui_dynamic_cast<AccessibleElementForm*>(element))
		return get_state(*accessible_form);
	if (auto* accessible_element = rmlui_dynamic_cast<AccessibleElement*>(element))
		return get_state(*accessible_element);

	return nullptr;
}

const ElementAccessibilityState* AccessibilityBridge::GetElementAccessibilityState(const Element* element) const
{
	return GetElementAccessibilityState(const_cast<Element*>(element));
}

DocumentAccessibilityState* AccessibilityBridge::GetDocumentAccessibilityState(const Element& element) const
{
	ElementDocument* owner_document = element.GetOwnerDocument();
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(owner_document);
	return accessible_document ? &accessible_document->GetDocumentAccessibilityState() : nullptr;
}

void AccessibilityBridge::BindElement(ElementAccessibilityState& state)
{
	if (state.bridge == this)
		return;

	if (state.bridge)
		state.bridge->UnbindElement(state);

	state.bridge = this;
	state.node_id = next_node_id++;
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(state.element);
	RMLUI_ASSERT(document_state);
	if (!document_state)
	{
		state.bridge = nullptr;
		state.node_id = 0;
		return;
	}
	document_state->bound_elements.push_back(&state);
	const auto [iterator, inserted] = document_state->element_states.emplace(&state.element, &state);
	(void)iterator;
	RMLUI_ASSERT(inserted);
	QueueDirtyElement(state,
		AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Children);
}

void AccessibilityBridge::UnbindElement(ElementAccessibilityState& state)
{
	if (state.bridge != this)
		return;

	RemoveAccessibilityRelationSource(&state.element, true);
	DestroyAccessibilityRelations(state);
	RemoveDirtyElement(state);
	if (DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(state.element))
	{
		std::erase(document_state->bound_elements, &state);
		const std::size_t erased = document_state->element_states.erase(&state.element);
		RMLUI_ASSERT(erased == 1);
	}
	ContextState* context_state = GetContextState(state.element);
	if (context_state)
	{
		context_state->removed_node_ids.push_back(state.node_id);
		for (const AccessibilityNodeId text_run_node_id : state.text_run_node_ids)
			context_state->removed_node_ids.push_back(text_run_node_id);
		if (state.document_text_run_node_id != 0)
			context_state->removed_node_ids.push_back(state.document_text_run_node_id);
	}
	state.dirty_flags = AccessibilityDirtyFlag::None;
	state.node_id = 0;
	state.text_run_node_ids.clear();
	state.document_text_run_node_id = 0;
	state.bridge = nullptr;
}

void AccessibilityBridge::QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags)
{
	if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Subtree))
	{
		if (DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(state.element))
		{
			document_state->accessibility_relations_dirty = true;
			document_state->radio_groups_dirty = true;
		}
	}

	state.dirty_flags |= dirty_flags;
	if (state.dirty_link.previous_next)
		return;

	ContextState* context_state = GetContextState(state.element);
	if (!context_state)
		return;
	context_state->QueueDirtyElement(state);
}

void AccessibilityBridge::InvalidateRadioGroups(Element& element)
{
	if (DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(element))
		document_state->radio_groups_dirty = true;
}

void AccessibilityBridge::RemoveDirtyElement(ElementAccessibilityState& state)
{
	if (ContextState* context_state = GetContextState(state.element))
		context_state->RemoveDirtyElement(state);
	else
	{
		RMLUI_ASSERT(!state.dirty_link.previous_next);
	}
}

void AccessibilityBridge::ResolveAccessibilityRelations(ElementAccessibilityState& target)
{
	auto resolve_id_references = [this, &target](const char* attribute_name, const char* aria_name, AccessibilityRelationType type) {
		const String references = GetAccessibilityStringAttribute(target.element, attribute_name, aria_name);
		std::size_t offset = 0;
		while (offset < references.size())
		{
			while (offset < references.size() && std::isspace(static_cast<unsigned char>(references[offset])))
				++offset;
			const std::size_t id_begin = offset;
			while (offset < references.size() && !std::isspace(static_cast<unsigned char>(references[offset])))
				++offset;
			if (id_begin == offset)
				continue;

			const String id = references.substr(id_begin, offset - id_begin);
			if (ElementDocument* owner_document = target.element.GetOwnerDocument())
			{
				if (Element* source = owner_document->GetElementById(id))
					CreateAccessibilityRelation(type, *source, target);
			}
		}
	};

	resolve_id_references("data-a11y-labelledby", "aria-labelledby", AccessibilityRelationType::LabelledBy);
	resolve_id_references("data-a11y-describedby", "aria-describedby", AccessibilityRelationType::DescribedBy);
	resolve_id_references("data-a11y-controls", "aria-controls", AccessibilityRelationType::Controls);
	resolve_id_references("data-a11y-owns", "aria-owns", AccessibilityRelationType::Owns);
}

void AccessibilityBridge::ResolveNativeLabelRelations(Element& element)
{
	if (element.GetTagName() == "label")
	{
		if (Element* target_element = FindNativeLabelTarget(element))
		{
			if (ElementAccessibilityState* target = GetElementAccessibilityState(target_element); target && target->bridge == this)
				CreateAccessibilityRelation(AccessibilityRelationType::Label, element, *target);
		}
	}

	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
		ResolveNativeLabelRelations(*element.GetChild(i));
}

Element* AccessibilityBridge::FindNativeLabelTarget(Element& label) const
{
	const String target_id = label.GetAttribute<String>("for", "");
	if (!target_id.empty())
	{
		Element* target = label.GetElementById(target_id);
		return target != &label ? target : nullptr;
	}
	return FindFirstLabelableDescendant(label);
}

void AccessibilityBridge::CreateAccessibilityRelation(
	AccessibilityRelationType type, Element& source_element, ElementAccessibilityState& target)
{
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(target.element);
	if (!document_state || source_element.GetOwnerDocument() != target.element.GetOwnerDocument())
		return;

	for (AccessibilityRelation* relation = target.relations_head; relation; relation = relation->target_link.next)
	{
		if (relation->type == type && relation->source->element.get() == &source_element)
			return;
	}

	auto [source_iterator, inserted] = document_state->relation_sources.try_emplace(&source_element, source_element);
	(void)inserted;
	AccessibilityRelationSource& source = source_iterator->second;

	std::size_t slot_index = 0;
	if (document_state->first_free_relation_slot != invalid_relation_slot)
	{
		slot_index = document_state->first_free_relation_slot;
		AccessibilityRelationSlot& slot = document_state->relation_slots[slot_index];
		document_state->first_free_relation_slot = std::get<std::size_t>(slot);
		slot.emplace<AccessibilityRelation>(type, &source, &target, slot_index);
	}
	else
	{
		slot_index = document_state->relation_slots.size();
		document_state->relation_slots.emplace_back(std::in_place_type<std::size_t>, invalid_relation_slot);
		document_state->relation_slots.back().emplace<AccessibilityRelation>(type, &source, &target, slot_index);
	}

	AccessibilityRelation& relation = std::get<AccessibilityRelation>(document_state->relation_slots[slot_index]);
	relation.source_link.next = source.dependents_head;
	if (source.dependents_head)
		source.dependents_head->source_link.previous_next = &relation.source_link.next;
	source.dependents_head = &relation;
	relation.source_link.previous_next = &source.dependents_head;

	relation.target_link.previous_next = target.relations_tail_next;
	*target.relations_tail_next = &relation;
	target.relations_tail_next = &relation.target_link.next;

	QueueDirtyElement(target, AccessibilityDirtyFlag::Semantics);
}

void AccessibilityBridge::DestroyAccessibilityRelation(AccessibilityRelation& relation)
{
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(relation.target->element);
	RMLUI_ASSERT(document_state);
	if (!document_state)
		return;

	*relation.source_link.previous_next = relation.source_link.next;
	if (relation.source_link.next)
		relation.source_link.next->source_link.previous_next = relation.source_link.previous_next;

	*relation.target_link.previous_next = relation.target_link.next;
	if (relation.target_link.next)
		relation.target_link.next->target_link.previous_next = relation.target_link.previous_next;
	else
		relation.target->relations_tail_next = relation.target_link.previous_next;

	const std::size_t slot_index = relation.slot_index;
	document_state->relation_slots[slot_index].emplace<std::size_t>(document_state->first_free_relation_slot);
	document_state->first_free_relation_slot = slot_index;
}

void AccessibilityBridge::DestroyAccessibilityRelations(ElementAccessibilityState& target)
{
	while (target.relations_head)
		DestroyAccessibilityRelation(*target.relations_head);
}

void AccessibilityBridge::RemoveAccessibilityRelationSource(Element* source_element, bool invalidate_dependents)
{
	if (!source_element)
		return;
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(*source_element);
	if (!document_state)
		return;
	const auto source_iterator = document_state->relation_sources.find(source_element);
	if (source_iterator == document_state->relation_sources.end())
		return;

	AccessibilityRelationSource& source = source_iterator->second;
	while (source.dependents_head)
	{
		AccessibilityRelation& relation = *source.dependents_head;
		if (invalidate_dependents && relation.target->bridge == this)
			QueueDirtyElement(*relation.target, AccessibilityDirtyFlag::Semantics);
		DestroyAccessibilityRelation(relation);
	}
	document_state->relation_sources.erase(source_iterator);
	document_state->accessibility_relations_dirty = true;
}

void AccessibilityBridge::InvalidateAccessibilityDependents(Element& changed_element, bool include_descendant_sources)
{
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(changed_element);
	if (!document_state)
		return;
	for (Element* element = &changed_element; element; element = element->GetParentNode())
	{
		const auto source_iterator = document_state->relation_sources.find(element);
		if (source_iterator != document_state->relation_sources.end())
			InvalidateAccessibilityRelationSource(source_iterator->second);
	}

	if (include_descendant_sources)
	{
		for (auto& [element, source] : document_state->relation_sources)
		{
			if (element != &changed_element && changed_element.Contains(element))
				InvalidateAccessibilityRelationSource(source);
		}
	}
}

void AccessibilityBridge::InvalidateAccessibilityRelationSource(AccessibilityRelationSource& source)
{
	Element* source_element = source.element.get();
	DocumentAccessibilityState* document_state =
		source_element ? GetDocumentAccessibilityState(*source_element) : nullptr;
	if (!document_state || source.propagation_generation == document_state->relation_propagation_generation)
		return;
	source.propagation_generation = document_state->relation_propagation_generation;

	for (AccessibilityRelation* relation = source.dependents_head; relation; relation = relation->source_link.next)
	{
		if (relation->target->bridge == this)
			QueueDirtyElement(*relation->target, AccessibilityDirtyFlag::Semantics);
	}
}

void AccessibilityBridge::TrackTextElement(ElementText& element)
{
	DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(element);
	if (!document_state)
		return;
	const auto iterator = std::find_if(document_state->tracked_text_elements.begin(), document_state->tracked_text_elements.end(),
		[&element](const TrackedAccessibilityTextElement& tracked) { return tracked.element.get() == &element; });
	if (iterator == document_state->tracked_text_elements.end())
		document_state->tracked_text_elements.push_back({element.GetObserverPtr(), element.GetText()});
}

void AccessibilityBridge::UntrackTextElement(ElementText& element)
{
	if (DocumentAccessibilityState* document_state = GetDocumentAccessibilityState(element))
		std::erase_if(document_state->tracked_text_elements,
			[&element](const TrackedAccessibilityTextElement& tracked) { return tracked.element.get() == &element; });
}

Element* AccessibilityBridge::FindAccessibleAncestor(Element* element) const
{
	while (element)
	{
		const ElementAccessibilityState* state = GetElementAccessibilityState(element);
		if (state && state->GetNodeId() != 0 && IsElementIncludedInAccessibilityTree(*element))
			return element;
		element = element->GetParentNode();
	}
	return nullptr;
}

void AccessibilityBridge::AddAffectedElement(std::vector<Element*>& affected_elements, Element* element) const
{
	if (element)
		affected_elements.push_back(element);
}

bool AccessibilityBridge::IsElementInVisibleDocument(const Element& element) const
{
	const ElementDocument* owner_document = element.GetOwnerDocument();
	if (!owner_document || !owner_document->IsVisible(true))
		return false;
	const ContextState* context_state = GetContextState(element);
	if (!context_state)
		return false;
	const auto tracked = std::find_if(context_state->documents.begin(), context_state->documents.end(),
		[owner_document](const ObserverPtr<Element>& candidate) { return candidate == owner_document; });
	return tracked != context_state->documents.end() && element.IsVisible(true);
}

bool AccessibilityBridge::IsElementIncludedInAccessibilityTree(const Element& element) const
{
	const ElementAccessibilityState* state = GetElementAccessibilityState(&element);
	return state && state->GetNodeId() != 0 && IsElementInVisibleDocument(element) && !IsAccessibilityHidden(element) &&
		!GetAccessibilityRole(element).empty();
}

void AccessibilityBridge::ReconcileAccessibleSubtree(Element& element, std::vector<Element*>& affected_elements,
	std::vector<AccessibilityNodeId>& inaccessible_node_ids) const
{
	if (ElementAccessibilityState* state = GetElementAccessibilityState(&element); state && state->GetNodeId() != 0)
	{
		if (IsElementIncludedInAccessibilityTree(element))
			AddAffectedElement(affected_elements, &element);
		else if (!GetAccessibilityRole(element).empty())
		{
			inaccessible_node_ids.push_back(state->node_id);
			for (const AccessibilityNodeId text_run_node_id : state->text_run_node_ids)
				inaccessible_node_ids.push_back(text_run_node_id);
			if (state->document_text_run_node_id != 0)
				inaccessible_node_ids.push_back(state->document_text_run_node_id);
		}
	}

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
		ReconcileAccessibleSubtree(*element.GetChild(i), affected_elements, inaccessible_node_ids);
}

bool AccessibilityBridge::GetElementBounds(Element& element, Rectanglef& bounds) const
{
	return ElementUtilities::GetBoundingBox(bounds, &element, BoxArea::Border);
}

bool AccessibilityBridge::UpdateElementSnapshots(Element& element, std::vector<AccessibilityNodeId>& changed_node_ids)
{
	if (!IsElementIncludedInAccessibilityTree(element))
		return false;
	ContextState* context_state = GetContextState(element);
	if (!context_state)
		return false;

	const ElementAccessibilityState* state = GetElementAccessibilityState(&element);
	const std::vector<AccessibilityNodeId> old_text_run_node_ids = state ? state->text_run_node_ids : std::vector<AccessibilityNodeId>{};
	const AccessibilityNodeId old_document_text_run_node_id = state ? state->document_text_run_node_id : 0;
	NodeSnapshot node = BuildNodeSnapshot(element);
	const bool has_text_run = IsTextInputRole(node.role);
	const bool has_document_text_run = IsDocumentTextRole(node.role) &&
		GetPresentationMode(element) == AccessibilityPresentationMode::Document;

	bool changed = UpdateNodeSnapshot(*context_state, std::move(node), changed_node_ids);
	if (has_text_run && state)
	{
		if (auto* input = rmlui_dynamic_cast<ElementFormControlInput*>(&element))
		{
			if (!state->text_run_node_ids.empty())
				changed |= UpdateNodeSnapshot(
					*context_state, BuildTextRunSnapshot(*input, state->text_run_node_ids.front()), changed_node_ids);
		}
		else if (auto* text_area = rmlui_dynamic_cast<ElementFormControlTextArea*>(&element))
		{
			for (NodeSnapshot text_run : BuildTextRunSnapshots(*text_area, state->text_run_node_ids))
				changed |= UpdateNodeSnapshot(*context_state, std::move(text_run), changed_node_ids);
		}
	}
	if (has_document_text_run && state && state->document_text_run_node_id != 0)
		changed |= UpdateNodeSnapshot(*context_state,
			BuildDocumentTextRunSnapshot(element, state->document_text_run_node_id), changed_node_ids);
	const auto& current_text_run_node_ids = state ? state->text_run_node_ids : old_text_run_node_ids;
	for (const AccessibilityNodeId old_id : old_text_run_node_ids)
	{
		if (std::find(current_text_run_node_ids.begin(), current_text_run_node_ids.end(), old_id) ==
			current_text_run_node_ids.end())
			changed |= RemoveNodeSnapshot(*context_state, old_id);
	}
	const AccessibilityNodeId current_document_text_run_node_id = state ? state->document_text_run_node_id : 0;
	if (old_document_text_run_node_id != 0 && old_document_text_run_node_id != current_document_text_run_node_id)
		changed |= RemoveNodeSnapshot(*context_state, old_document_text_run_node_id);
	return changed;
}

AccessibilityBridge::NodeSnapshot AccessibilityBridge::BuildNodeSnapshot(Element& element)
{
	NodeSnapshot node;
	ElementAccessibilityState* state = GetElementAccessibilityState(&element);
	if (state)
		node.id = state->GetNodeId();
	node.role = GetAccessibilityRole(element);
	const bool has_document_text_run = IsDocumentTextRole(node.role) &&
		GetPresentationMode(element) == AccessibilityPresentationMode::Document;
	if (state)
	{
		if (has_document_text_run && state->document_text_run_node_id == 0)
			state->document_text_run_node_id = next_node_id++;
		else if (!has_document_text_run)
			state->document_text_run_node_id = 0;
	}
	node.name = GetAccessibleName(element);
	node.description = GetAccessibleDescription(element);
	if (state)
	{
		for (const AccessibilityRelation* relation = state->relations_head; relation; relation = relation->target_link.next)
		{
			Element* source_element = relation->source ? relation->source->element.get() : nullptr;
			const ElementAccessibilityState* source_state = GetElementAccessibilityState(source_element);
			if (!source_state || source_state->GetNodeId() == 0)
				continue;
			if (relation->type == AccessibilityRelationType::LabelledBy || relation->type == AccessibilityRelationType::Label)
				node.relations.labelled_by.push_back(source_state->GetNodeId());
			else if (relation->type == AccessibilityRelationType::DescribedBy)
				node.relations.described_by.push_back(source_state->GetNodeId());
			else if (relation->type == AccessibilityRelationType::Controls)
				node.relations.controls.push_back(source_state->GetNodeId());
			else if (relation->type == AccessibilityRelationType::Owns)
				node.relations.owns.push_back(source_state->GetNodeId());
		}
	}
	node.is_disabled = GetAccessibilityBoolAttribute(element, "data-a11y-disabled", "aria-disabled", false);
	if (element.HasAttribute("data-a11y-required") || element.HasAttribute("aria-required"))
	{
		node.has_required = true;
		node.is_required = GetAccessibilityBoolAttribute(element, "data-a11y-required", "aria-required", false);
	}
	if (element.HasAttribute("data-a11y-readonly") || element.HasAttribute("aria-readonly"))
	{
		node.has_read_only = true;
		node.is_read_only = GetAccessibilityBoolAttribute(element, "data-a11y-readonly", "aria-readonly", false);
	}
	const String invalid = GetAccessibilityStringAttribute(element, "data-a11y-invalid", "aria-invalid");
	if (!invalid.empty() && invalid != "false")
	{
		node.has_invalid = true;
		node.invalid_state = invalid == "grammar" ? InvalidState::Grammar : invalid == "spelling" ? InvalidState::Spelling : InvalidState::True;
	}
	const String current = GetAccessibilityStringAttribute(element, "data-a11y-current", "aria-current");
	if (!current.empty() && current != "false")
	{
		node.has_current = true;
		node.current_state = current == "page" ? AriaCurrent::Page : current == "step" ? AriaCurrent::Step : current == "location" ? AriaCurrent::Location :
		current == "date" ? AriaCurrent::Date : current == "time" ? AriaCurrent::Time : AriaCurrent::True;
	}
	const String popup = GetAccessibilityStringAttribute(element, "data-a11y-haspopup", "aria-haspopup");
	if (!popup.empty() && popup != "false")
	{
		node.has_popup = true;
		node.popup_type = popup == "listbox" ? PopupType::Listbox : popup == "tree" ? PopupType::Tree : popup == "grid" ? PopupType::Grid : popup == "dialog" ? PopupType::Dialog : PopupType::Menu;
	}
	node.is_busy = GetAccessibilityBoolAttribute(element, "data-a11y-busy", "aria-busy", false);
	node.is_modal = GetAccessibilityBoolAttribute(element, "data-a11y-modal", "aria-modal", false);
	if (node.role == "link" && element.HasAttribute("href"))
	{
		node.url = element.GetAttribute<String>("href", "");
		node.has_url = !node.url.empty();
	}
	const String live = GetAccessibilityStringAttribute(element, "data-a11y-live", "aria-live");
	if (live == "off")
	{
		node.has_live = true;
		node.live = LivePoliteness::Off;
	}
	else if (live == "polite" || (live.empty() && node.role == "status"))
	{
		node.has_live = true;
		node.live = LivePoliteness::Polite;
	}
	else if (live == "assertive" || (live.empty() && node.role == "alert"))
	{
		node.has_live = true;
		node.live = LivePoliteness::Assertive;
	}
	const bool default_live_atomic = node.role == "status" || node.role == "alert";
	node.is_live_atomic = element.HasAttribute("data-a11y-atomic") ?
		element.GetAttribute<bool>("data-a11y-atomic", default_live_atomic) :
		element.GetAttribute<bool>("aria-atomic", default_live_atomic);

	const String& tag_name = element.GetTagName();
	if (element.HasAttribute("aria-level"))
		node.level = element.GetAttribute<std::size_t>("aria-level", 0);
	else if (node.role == "heading" && tag_name.size() == 2 && tag_name[0] == 'h' && tag_name[1] >= '1' &&
		tag_name[1] <= '6')
		node.level = std::size_t(tag_name[1] - '0');
	if (node.role == "checkbox" || node.role == "radio-button" || IsSingleLineTextInputRole(node.role) ||
		node.role == "slider")
	{
		if (auto* input = rmlui_dynamic_cast<ElementFormControlInput*>(&element))
		{
			node.is_disabled = node.is_disabled || input->IsDisabled();
			if (IsSingleLineTextInputRole(node.role))
			{
				if (state && state->text_run_node_ids.empty())
					state->text_run_node_ids.push_back(next_node_id++);

				int selection_start = 0;
				int selection_end = 0;
				input->GetSelection(&selection_start, &selection_end, nullptr);
				if (state && state->HasTextSelection())
				{
					selection_start = state->GetTextSelectionAnchor();
					selection_end = state->GetTextSelectionFocus();
				}
				const std::size_t character_count = StringUtilities::LengthUTF8(input->GetValue());
				node.has_text_selection = state && !state->text_run_node_ids.empty();
				auto& selection = node.EnsureTextSelectionData();
				selection.anchor_node_id = node.has_text_selection ? state->text_run_node_ids.front() : 0;
				selection.focus_node_id = selection.anchor_node_id;
				selection.anchor_offset = std::min(std::size_t(std::max(selection_start, 0)), character_count);
				selection.focus_offset = std::min(std::size_t(std::max(selection_end, 0)), character_count);
			}
			else if (node.role == "slider")
			{
				node.has_numeric_value = true;
				auto& numeric = node.EnsureNumericData();
				numeric.value = input->GetAttribute<float>("value", 0.f);
				numeric.minimum = input->GetAttribute<float>("min", 0.f);
				numeric.maximum = input->GetAttribute<float>("max", 100.f);
				const double step = input->GetAttribute<float>("step", 1.f);
				numeric.step = step == 0 ? 1 : std::abs(step);
				node.is_vertical = input->GetAttribute<String>("orientation", "horizontal") == "vertical";
			}
			else if (node.role == "radio-button")
				AddRadioGroupMetadata(*input, node);
		}
		if (node.role == "checkbox" || node.role == "radio-button")
			node.is_checked = element.HasAttribute("aria-checked") ?
				GetAccessibilityBoolAttribute(element, "checked", "aria-checked", false) : element.HasAttribute("checked");
		else if (IsSingleLineTextInputRole(node.role))
			node.placeholder = element.GetAttribute<String>("placeholder", "");
	}
	else if (node.role == "multiline-text-input")
	{
		if (auto* text_area = rmlui_dynamic_cast<ElementFormControlTextArea*>(&element))
		{
			node.is_disabled = node.is_disabled || text_area->IsDisabled();
			if (state)
			{
				const String& value = text_area->GetValue();
				const std::size_t newline_count = std::count(value.begin(), value.end(), '\n');
				// AccessKit represents document-end with an empty trailing text run.
				const std::size_t line_count = newline_count +
					((value.empty() || value.back() == '\n') ? 1 : 2);
				while (state->text_run_node_ids.size() < line_count)
					state->text_run_node_ids.push_back(next_node_id++);
				state->text_run_node_ids.resize(line_count);
			}

			int selection_start = 0;
			int selection_end = 0;
			text_area->GetSelection(&selection_start, &selection_end, nullptr);
			if (state && state->HasTextSelection())
			{
				selection_start = state->GetTextSelectionAnchor();
				selection_end = state->GetTextSelectionFocus();
			}
			const std::size_t character_count = StringUtilities::LengthUTF8(text_area->GetValue());
			node.has_text_selection = state && !state->text_run_node_ids.empty();
			auto& selection = node.EnsureTextSelectionData();
			selection.anchor_offset = std::min(std::size_t(std::max(selection_start, 0)), character_count);
			selection.focus_offset = std::min(std::size_t(std::max(selection_end, 0)), character_count);
			if (node.has_text_selection)
			{
				const String& value = text_area->GetValue();
				const auto get_position = [&](std::size_t offset) {
					if (offset == StringUtilities::LengthUTF8(value) && !value.empty() && value.back() != '\n')
						return std::pair{state->text_run_node_ids.size() - 1, std::size_t(0)};
					std::size_t line = 0;
					std::size_t line_start = 0;
					const int byte_offset = StringUtilities::ConvertCharacterOffsetToByteOffset(value, int(offset));
					std::size_t character_index = 0;
					for (int byte_index = 0; byte_index < byte_offset;)
					{
						if (value[std::size_t(byte_index)] == '\n')
						{
							++line;
							line_start = character_index + 1;
						}
						const char byte_value = value[std::size_t(byte_index)];
						if ((static_cast<unsigned char>(byte_value) & 0xc0) != 0x80)
							++character_index;
						++byte_index;
					}
					return std::pair{line, offset - line_start};
				};
				auto& selection_position = node.EnsureTextSelectionData();
				auto [anchor_line, anchor_offset] = get_position(selection_position.anchor_offset);
				auto [focus_line, focus_offset] = get_position(selection_position.focus_offset);
				anchor_line = std::min(anchor_line, state->text_run_node_ids.size() - 1);
				focus_line = std::min(focus_line, state->text_run_node_ids.size() - 1);
				selection_position.anchor_node_id = state->text_run_node_ids[anchor_line];
				selection_position.focus_node_id = state->text_run_node_ids[focus_line];
				selection_position.anchor_offset = anchor_offset;
				selection_position.focus_offset = focus_offset;
			}
			node.placeholder = text_area->GetAttribute<String>("placeholder", "");
		}
	}
	else if (node.role == "progress-indicator")
	{
		if (auto* progress = rmlui_dynamic_cast<ElementProgress*>(&element))
		{
			node.has_numeric_value = true;
			auto& numeric = node.EnsureNumericData();
			numeric.value = progress->GetValue();
			numeric.minimum = 0;
			numeric.maximum = progress->GetMax();
		}
	}
	else if (node.role == "combo-box")
	{
		if (auto* select = rmlui_dynamic_cast<ElementFormControlSelect*>(&element))
		{
			node.is_disabled = node.is_disabled || select->IsDisabled();
			node.has_expanded = true;
			node.is_expanded = select->IsSelectBoxVisible();

			const int selection = select->GetSelection();
			if (selection >= 0)
			{
				if (Element* option = select->GetOption(selection))
				{
					node.value = GetAccessibleText(*option, true);
					if (node.is_expanded)
					{
						if (const ElementAccessibilityState* option_state = GetElementAccessibilityState(option))
							node.active_descendant = option_state->GetNodeId();
					}
				}
			}
		}
	}
	else if (node.role == "menu-list-option" || node.role == "tab")
	{
		node.is_selected = node.is_selected || (node.role == "tab" ? element.IsPseudoClassSet("selected") : element.HasAttribute("selected"));
		node.is_disabled = node.is_disabled || element.HasAttribute("disabled");
	}
	if (node.role == "list-item" || node.role == "menu-item")
	{
		if (Element* parent = element.GetParentNode())
		{
			std::size_t position = 0;
			std::size_t size = 0;
			for (int i = 0; i < parent->GetNumChildren(); ++i)
			{
				Element* sibling = parent->GetChild(i);
				if (sibling && GetAccessibilityRole(*sibling) == node.role)
				{
					if (sibling == &element)
						position = size;
					++size;
				}
			}
			node.position_in_set = position;
			node.size_of_set = size;
		}
	}
	else if (node.role == "row")
	{
		if (Element* parent = element.GetParentNode())
		{
			std::size_t index = 0;
			std::size_t count = 0;
			for (int i = 0; i < parent->GetNumChildren(); ++i)
			{
				Element* sibling = parent->GetChild(i);
				if (sibling && GetAccessibilityRole(*sibling) == "row")
				{
					if (sibling == &element)
						index = count;
					++count;
				}
			}
			node.table.has_row_index = count != 0;
			node.table.row_index = index;
			node.table.row_count = count;
		}
	}
	else if (node.role == "cell" || node.role == "row-header" || node.role == "column-header")
	{
		if (Element* row = element.GetParentNode())
		{
			std::size_t index = 0;
			std::size_t count = 0;
			for (int i = 0; i < row->GetNumChildren(); ++i)
			{
				Element* sibling = row->GetChild(i);
				const String sibling_role = sibling ? GetAccessibilityRole(*sibling) : String{};
				if (sibling && (sibling_role == "cell" || sibling_role == "row-header" || sibling_role == "column-header"))
				{
					if (sibling == &element)
						index = count;
					++count;
				}
			}
			node.table.has_column_index = count != 0;
			node.table.column_index = index;
			node.table.column_count = count;
		}
	}
	if (element.HasAttribute("aria-selected") || element.HasAttribute("data-a11y-selected"))
		node.is_selected = GetAccessibilityBoolAttribute(element, "data-a11y-selected", "aria-selected", node.is_selected);
	if (element.HasAttribute("aria-expanded") || element.HasAttribute("data-a11y-expanded"))
	{
		node.has_expanded = true;
		node.is_expanded = GetAccessibilityBoolAttribute(element, "data-a11y-expanded", "aria-expanded", false);
	}
	else if (node.role == "disclosure-triangle" && element.GetParentNode())
	{
		node.has_expanded = true;
		node.is_expanded = element.GetParentNode()->HasAttribute("open");
	}
	if (element.HasAttribute("aria-valuenow"))
	{
		node.has_numeric_value = true;
		auto& numeric = node.EnsureNumericData();
		numeric.value = element.GetAttribute<double>("aria-valuenow", 0.0);
	}
	if (element.HasAttribute("aria-valuemin"))
	{
		node.has_numeric_value = true;
		auto& numeric = node.EnsureNumericData();
		numeric.minimum = element.GetAttribute<double>("aria-valuemin", numeric.minimum);
	}
	if (element.HasAttribute("aria-valuemax"))
	{
		node.has_numeric_value = true;
		auto& numeric = node.EnsureNumericData();
		numeric.maximum = element.GetAttribute<double>("aria-valuemax", numeric.maximum);
	}
	if (element.HasAttribute("aria-valuetext"))
	node.value = element.GetAttribute<String>("aria-valuetext", "");
	node.has_bounds = GetElementBounds(element, node.bounds);

	AppendSnapshotChildren(element, node.children);
	if (node.role == "document" && GetPresentationMode(element) == AccessibilityPresentationMode::Document)
		AppendDocumentTextRunChildren(element, node.children);
	if (node.role == "radio-group")
	{
		for (AccessibilityNodeId child_id : node.children)
		{
			Element* child = FindElementByNodeId(element, child_id);
			if (child && GetAccessibilityRole(*child) == "radio-button")
				++node.size_of_set;
		}
	}
	if (IsTextInputRole(node.role) && state)
	{
		node.text_run_node_ids = state->text_run_node_ids;
		node.children.insert(node.children.end(), state->text_run_node_ids.begin(), state->text_run_node_ids.end());
	}
	return node;
}

void AccessibilityBridge::AddRadioGroupMetadata(ElementFormControlInput& input, NodeSnapshot& node) const
{
	Element* const scope = GetRadioGroupScope(input);
	if (!scope)
		return;

	ElementList inputs;
	ElementUtilities::GetElementsByTagName(inputs, scope, "input");
	const String& group_name = input.GetName();
	for (Element* element : inputs)
	{
		auto* candidate = rmlui_dynamic_cast<ElementFormControlInput*>(element);
		if (!candidate || candidate->GetAttribute<String>("type", "text") != "radio" ||
			candidate->GetName() != group_name || GetRadioGroupScope(*candidate) != scope ||
			!IsElementIncludedInAccessibilityTree(*candidate))
		{
			continue;
		}

		const ElementAccessibilityState* state = GetElementAccessibilityState(candidate);
		if (!state || state->GetNodeId() == 0)
			continue;
		if (candidate == &input)
			node.position_in_set = node.radio_group.size();
		node.radio_group.push_back(state->GetNodeId());
	}
	node.size_of_set = node.radio_group.size();
}

AccessibilityBridge::NodeSnapshot AccessibilityBridge::BuildDocumentTextRunSnapshot(
	Element& element, AccessibilityNodeId node_id) const
{
	NodeSnapshot node;
	node.id = node_id;
	node.role = "text-run";
	node.value = GetAccessibleText(element, false);
	// Document-mode runs represent block-level semantic elements. Delimit them
	// so consumers can expose useful line boundaries while concatenating the
	// direct runs into the document's read-only text stream.
	node.value += "\n";
	node.has_bounds = GetElementBounds(element, node.bounds);

	const char* character = node.value.data();
	const char* const end = character + node.value.size();
	while (character != end)
	{
		const char* const next = StringUtilities::SeekForwardUTF8(character + 1, end);
		node.character_lengths.push_back(static_cast<std::uint8_t>(next - character));
		character = next;
	}
	return node;
}

AccessibilityBridge::NodeSnapshot AccessibilityBridge::BuildTextRunSnapshot(
	ElementFormControlInput& input, AccessibilityNodeId node_id) const
{
	NodeSnapshot node;
	node.id = node_id;
	node.role = "text-run";
	node.value = GetAccessibleTextValue(input);

	const char* character = node.value.data();
	const char* const end = character + node.value.size();
	while (character != end)
	{
		const char* const next = StringUtilities::SeekForwardUTF8(character + 1, end);
		node.character_lengths.push_back(static_cast<std::uint8_t>(next - character));
		character = next;
	}
	return node;
}

std::vector<AccessibilityBridge::NodeSnapshot> AccessibilityBridge::BuildTextRunSnapshots(
	ElementFormControlTextArea& text_area, const std::vector<AccessibilityNodeId>& node_ids) const
{
	std::vector<NodeSnapshot> result;
	const String& value = text_area.GetValue();
	std::size_t line_start_character = 0;
	std::size_t line_index = 0;
	const char* character = value.data();
	const char* const end = character + value.size();
	while (line_index < node_ids.size())
	{
		std::size_t line_end_character = line_start_character;
		const char* line_end = character;
		while (line_end != end)
		{
			const char* next = StringUtilities::SeekForwardUTF8(line_end + 1, end);
			const bool ends_line = *line_end == '\n';
			++line_end_character;
			line_end = next;
			if (ends_line)
				break;
		}
		NodeSnapshot node;
		node.id = node_ids[line_index++];
		node.role = "text-run";
		const int start_byte = StringUtilities::ConvertCharacterOffsetToByteOffset(value, int(line_start_character));
		const int end_byte = StringUtilities::ConvertCharacterOffsetToByteOffset(value, int(line_end_character));
		node.value = value.substr(std::size_t(start_byte), std::size_t(end_byte - start_byte));
		const char* current = node.value.data();
		const char* const node_end = current + node.value.size();
		while (current != node_end)
		{
			const char* next = StringUtilities::SeekForwardUTF8(current + 1, node_end);
			node.character_lengths.push_back(static_cast<std::uint8_t>(next - current));
			current = next;
		}
		result.push_back(std::move(node));
		line_start_character = line_end_character;
		character = line_end;
	}
	return result;
}

void AccessibilityBridge::AppendSnapshotChildren(Element& element, std::vector<AccessibilityNodeId>& children) const
{
	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child || !IsElementInVisibleDocument(*child))
			continue;

		if (IsElementIncludedInAccessibilityTree(*child))
		{
			if (const ElementAccessibilityState* state = GetElementAccessibilityState(child); state && state->GetNodeId() != 0)
				children.push_back(state->GetNodeId());
		}
		else
		{
			AppendSnapshotChildren(*child, children);
		}
	}
}

void AccessibilityBridge::AppendDocumentTextRunChildren(
	Element& element, std::vector<AccessibilityNodeId>& children)
{
	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child || !IsElementInVisibleDocument(*child))
			continue;

		const String role = GetAccessibilityRole(*child);
		if (IsDocumentTextRole(role))
		{
			if (ElementAccessibilityState* state = GetElementAccessibilityState(child))
			{
				if (state->document_text_run_node_id == 0)
					state->document_text_run_node_id = next_node_id++;
				children.push_back(state->document_text_run_node_id);
			}
		}
		AppendDocumentTextRunChildren(*child, children);
	}
}

bool Detail::NodeSnapshot::IsEquivalentTo(const NodeSnapshot& other) const
{
	return id == other.id && role == other.role && name == other.name && description == other.description &&
		value == other.value && placeholder == other.placeholder && level == other.level &&
		has_numeric_value == other.has_numeric_value && role_data == other.role_data && is_vertical == other.is_vertical &&
		has_bounds == other.has_bounds && (!has_bounds || bounds == other.bounds) &&
		is_checked == other.is_checked && is_disabled == other.is_disabled &&
		has_expanded == other.has_expanded && is_expanded == other.is_expanded &&
		is_selected == other.is_selected && has_required == other.has_required &&
		is_required == other.is_required && has_read_only == other.has_read_only &&
		is_read_only == other.is_read_only && has_invalid == other.has_invalid &&
		invalid_state == other.invalid_state && has_current == other.has_current &&
		current_state == other.current_state && has_popup == other.has_popup &&
		popup_type == other.popup_type && is_busy == other.is_busy && is_modal == other.is_modal &&
		has_url == other.has_url && url == other.url && active_descendant == other.active_descendant &&
		relations.labelled_by == other.relations.labelled_by && relations.described_by == other.relations.described_by &&
		relations.controls == other.relations.controls && relations.owns == other.relations.owns &&
		has_live == other.has_live && live == other.live &&
		is_live_atomic == other.is_live_atomic && has_text_selection == other.has_text_selection &&
		position_in_set == other.position_in_set && size_of_set == other.size_of_set &&
		table.has_row_index == other.table.has_row_index && table.has_column_index == other.table.has_column_index &&
		table.row_index == other.table.row_index && table.column_index == other.table.column_index && table.row_count == other.table.row_count &&
		table.column_count == other.table.column_count && character_lengths == other.character_lengths &&
		radio_group == other.radio_group && children == other.children;
}

AccessibilityBridge::NodeSnapshot* AccessibilityBridge::FindNodeSnapshot(
	ContextState& context_state, AccessibilityNodeId node_id)
{
	const auto iterator = std::find_if(context_state.node_snapshots.begin(), context_state.node_snapshots.end(),
		[node_id](const NodeSnapshot& node) { return node.id == node_id; });
	return iterator != context_state.node_snapshots.end() ? &*iterator : nullptr;
}

const AccessibilityBridge::NodeSnapshot* AccessibilityBridge::FindNodeSnapshot(
	const ContextState& context_state, AccessibilityNodeId node_id) const
{
	const auto iterator = std::find_if(context_state.node_snapshots.begin(), context_state.node_snapshots.end(),
		[node_id](const NodeSnapshot& node) { return node.id == node_id; });
	return iterator != context_state.node_snapshots.end() ? &*iterator : nullptr;
}

bool AccessibilityBridge::UpdateNodeSnapshot(
	ContextState& context_state, NodeSnapshot node, std::vector<AccessibilityNodeId>& changed_node_ids)
{
	auto iterator = std::find_if(context_state.node_snapshots.begin(), context_state.node_snapshots.end(),
		[&node](const NodeSnapshot& existing) { return existing.id == node.id; });
	if (iterator != context_state.node_snapshots.end() && iterator->IsEquivalentTo(node))
		return false;

	if (iterator == context_state.node_snapshots.end())
		context_state.node_snapshots.push_back(node);
	else
		*iterator = node;
	if (std::find(changed_node_ids.begin(), changed_node_ids.end(), node.id) == changed_node_ids.end())
		changed_node_ids.push_back(node.id);
	return true;
}

bool AccessibilityBridge::RemoveNodeSnapshot(ContextState& context_state, AccessibilityNodeId node_id)
{
	std::erase(context_state.pending_node_update_ids, node_id);
	return std::erase_if(context_state.node_snapshots,
			   [node_id](const NodeSnapshot& node) { return node.id == node_id; }) != 0;
}

String AccessibilityBridge::GetAccessibilityRole(const Element& element) const
{
	const String explicit_role = GetAccessibilityStringAttribute(element, "data-a11y-role", "role");
	if (!explicit_role.empty())
		return explicit_role;
	if (element.GetTagName() == "th" && element.GetAttribute<String>("scope", "col") == "row")
		return "row-header";
	if (const ElementAccessibilityState* state = GetElementAccessibilityState(&element);
		state && !state->GetDefaultRole().empty())
		return state->GetDefaultRole();

	const String& tag = element.GetTagName();
	if (tag == "body")
		return GetPresentationMode(element) == AccessibilityPresentationMode::Document ? "document" : "application";
	if (tag == "button")
		return "button";
	if (tag == "input" && (element.GetAttribute<String>("type", "text") == "button" ||
		element.GetAttribute<String>("type", "text") == "submit"))
		return "button";
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "checkbox")
		return "checkbox";
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "radio")
		return "radio-button";
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "range")
		return "slider";
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "text")
		return "text-input";
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "password")
		return "password-input";
	if (tag == "textarea")
		return "multiline-text-input";
	if (tag == "img")
	{
		const String alt = element.GetAttribute<String>("alt", "");
	const String label = GetAccessibilityStringAttribute(element, "data-a11y-label", "aria-label");
		return (!alt.empty() || !label.empty()) ? "image" : String{};
	}
	if (tag == "progress" || tag == "progressbar")
		return "progress-indicator";
	if (tag == "select")
		return "combo-box";
	if (tag == "selectbox")
		return "menu-list-popup";
	if (tag == "option")
		return "menu-list-option";
	if (tag == "tabs")
		return "tab-list";
	if (tag == "tab")
		return "tab";
	if (tag == "panel")
		return "tab-panel";
	if (tag == "p")
		return "paragraph";
	if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6')
		return "heading";

	return {};
}

AccessibilityPresentationMode AccessibilityBridge::GetPresentationMode(const Element& element) const
{
	const auto* accessible_document = rmlui_dynamic_cast<const AccessibleElementDocument*>(element.GetOwnerDocument());
	return accessible_document ? accessible_document->GetPresentationMode() : AccessibilityPresentationMode::Application;
}

String AccessibilityBridge::GetAccessibleName(const Element& element) const
{
	const String explicit_name = GetAccessibilityStringAttribute(element, "data-a11y-label", "aria-label");
	if (!explicit_name.empty())
		return explicit_name;

	bool has_relation = false;
	String related_name = GetAccessibilityRelationText(element, AccessibilityRelationType::LabelledBy, has_relation);
	if (has_relation)
		return related_name;

	related_name = GetAccessibilityRelationText(element, AccessibilityRelationType::Label, has_relation);
	if (has_relation)
		return related_name;

	const String role = GetAccessibilityRole(element);
	if (role == "document" || role == "application")
	{
		if (const ElementDocument* owner_document = element.GetOwnerDocument())
			return owner_document->GetTitle();
		return {};
	}
	if (role == "button" && element.GetTagName() == "input")
		return element.GetAttribute<String>("value", "");
	if (role == "image")
		return element.GetAttribute<String>("alt", "");
	if (role == "figure")
	{
		for (int i = 0; i < element.GetNumChildren(); ++i)
		{
			Element* child = element.GetChild(i);
			if (child && GetAccessibilityRole(*child) == "figure-caption")
				return GetAccessibleText(*child, true);
		}
	}
	if (role != "heading" && role != "paragraph" && role != "button" && role != "status" && role != "alert" &&
		role != "menu-list-option" && role != "tab" && role != "link" && role != "list-item" && role != "legend" &&
		role != "caption" && role != "cell" && role != "row-header" && role != "column-header" &&
		role != "figure-caption" && role != "menu-item" && role != "description-list" && role != "disclosure-triangle")
		return {};
	return GetAccessibleText(element);
}

String AccessibilityBridge::GetAccessibleDescription(const Element& element) const
{
	const String explicit_description = GetAccessibilityStringAttribute(element, "data-a11y-description", "aria-description");
	if (!explicit_description.empty())
		return explicit_description;

	bool has_relation = false;
	String description = GetAccessibilityRelationText(element, AccessibilityRelationType::DescribedBy, has_relation);
	return has_relation ? description : String{};
}

String AccessibilityBridge::GetAccessibilityRelationText(
	const Element& element, AccessibilityRelationType type, bool& has_relation) const
{
	has_relation = false;
	String result;
	const ElementAccessibilityState* state = GetElementAccessibilityState(&element);
	if (!state)
		return result;

	for (const AccessibilityRelation* relation = state->relations_head; relation; relation = relation->target_link.next)
	{
		if (relation->type != type)
			continue;
		has_relation = true;
		Element* source_element = relation->source->element.get();
		if (!source_element)
			continue;

		String source_text = GetAccessibleText(*source_element);
		if (source_text.empty())
			continue;
		if (!result.empty())
			result += ' ';
		result += source_text;
	}
	return result;
}

String AccessibilityBridge::GetAccessibleText(const Element& element, bool include_hidden) const
{
	String raw_text;
	AppendAccessibleText(element, &element, raw_text, include_hidden);

	String result;
	result.reserve(raw_text.size());
	bool pending_space = false;
	for (const unsigned char character : raw_text)
	{
		if (std::isspace(character))
		{
			pending_space = !result.empty();
			continue;
		}

		if (pending_space)
			result.push_back(' ');
		result.push_back(char(character));
		pending_space = false;
	}

	return result;
}

void AccessibilityBridge::AppendAccessibleText(
	const Element& element, const Element* name_root, String& text, bool include_hidden) const
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		const Element* child = element.GetChild(i);
		if (!child || (!include_hidden && !IsElementInVisibleDocument(*child)))
			continue;

		if (const auto* text_element = rmlui_dynamic_cast<const ElementText*>(child))
		{
			text += text_element->GetText();
			continue;
		}

		if (child != name_root && !GetAccessibilityRole(*child).empty())
			continue;

		AppendAccessibleText(*child, name_root, text, include_hidden);
	}
}

void AccessibilityBridge::LogUpdate(
	const ContextState& context_state, const std::vector<AccessibilityNodeId>& changed_node_ids) const
{
	Log::Message(Log::LT_INFO, "Accessibility tree updated (%zu changed nodes, %zu total):",
		changed_node_ids.size(), context_state.node_snapshots.size());
	for (const AccessibilityNodeId node_id : changed_node_ids)
	{
		const NodeSnapshot* node = FindNodeSnapshot(context_state, node_id);
		if (!node)
			continue;
		String child_ids;
		for (AccessibilityNodeId child_id : node->children)
		{
			if (!child_ids.empty())
				child_ids += ", ";
			child_ids += CreateString("%llu", static_cast<unsigned long long>(child_id));
		}
		String radio_group_ids;
		for (AccessibilityNodeId member_id : node->radio_group)
		{
			if (!radio_group_ids.empty())
				radio_group_ids += ", ";
			radio_group_ids += CreateString("%llu", static_cast<unsigned long long>(member_id));
		}

		const String bounds = node->has_bounds ?
			CreateString("[%.1f, %.1f, %.1f, %.1f]", node->bounds.Left(), node->bounds.Top(), node->bounds.Right(),
				node->bounds.Bottom()) :
			"none";
		String state;
		if (node->role == "checkbox")
			state = CreateString(" checked=%s disabled=%s", node->is_checked ? "true" : "false", node->is_disabled ? "true" : "false");
		else if (node->role == "radio-button")
			state = CreateString(" checked=%s disabled=%s position=%zu/%zu group=[%s]", node->is_checked ? "true" : "false",
				node->is_disabled ? "true" : "false", node->position_in_set + 1, node->size_of_set, radio_group_ids.c_str());
		else if (node->role == "slider")
		{
			const auto& numeric = node->GetNumericData();
			state = CreateString(" value=%g range=[%g, %g] step=%g orientation=%s disabled=%s", numeric.value,
				numeric.minimum, numeric.maximum, numeric.step,
				node->is_vertical ? "vertical" : "horizontal", node->is_disabled ? "true" : "false");
		}
		else if (node->role == "progress-indicator")
		{
			const auto& numeric = node->GetNumericData();
			state = CreateString(" value=%g range=[%g, %g] read-only=true", numeric.value,
				numeric.minimum, numeric.maximum);
		}
		else if (IsTextInputRole(node->role))
			state = CreateString(" placeholder=\"%s\" disabled=%s selection=[%zu, %zu]", node->placeholder.c_str(),
				 node->is_disabled ? "true" : "false", node->GetTextSelectionData().anchor_offset, node->GetTextSelectionData().focus_offset);
		else if (node->role == "text-run")
			state = CreateString(" value=\"%s\" characters=%zu", node->value.c_str(), node->character_lengths.size());
		else if (node->role == "combo-box")
			state = CreateString(" value=\"%s\" expanded=%s disabled=%s active-descendant=%llu", node->value.c_str(),
				node->is_expanded ? "true" : "false", node->is_disabled ? "true" : "false",
				static_cast<unsigned long long>(node->active_descendant));
		else if (node->role == "menu-list-option")
			state = CreateString(" selected=%s disabled=%s", node->is_selected ? "true" : "false",
				node->is_disabled ? "true" : "false");

		if (node->has_live)
		{
			const char* live = node->live == LivePoliteness::Polite ? "polite" :
				node->live == LivePoliteness::Assertive ? "assertive" : "off";
			state += CreateString(" live=%s atomic=%s", live, node->is_live_atomic ? "true" : "false");
		}
		Log::Message(Log::LT_INFO, "  node=%llu role=%s name=\"%s\" description=\"%s\"%s bounds=%s children=[%s]",
			static_cast<unsigned long long>(node->id), node->role.c_str(), node->name.c_str(), node->description.c_str(),
			state.c_str(), bounds.c_str(), child_ids.c_str());
	}
}

Element* AccessibilityBridge::FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const
{
	if (const ElementAccessibilityState* state = GetElementAccessibilityState(&element); state)
	{
		if (state->GetNodeId() == node_id)
			return &element;
		// Text runs are represented by AccessKit child nodes, but are not RmlUi
		// elements. Resolve actions targeting one of those runs to its textarea.
		if (std::find(state->GetTextRunNodeIds().begin(), state->GetTextRunNodeIds().end(), node_id) !=
			state->GetTextRunNodeIds().end())
			return &element;
	}

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
	{
		if (Element* result = FindElementByNodeId(*element.GetChild(i), node_id))
			return result;
	}

	return nullptr;
}

AccessibilityNodeId AccessibilityBridge::GetFocusedNodeId(const ContextState& context_state) const
{
	Element* element = context_state.context.GetFocusElement();
	while (element)
	{
		const ElementAccessibilityState* state = GetElementAccessibilityState(element);
		if (state && IsElementIncludedInAccessibilityTree(*element))
			return state->GetNodeId();
		element = element->GetParentNode();
	}

	return context_state.window_node_id;
}

bool AccessibilityBridge::UpdateFocusedNodeId(ContextState& context_state)
{
	const AccessibilityNodeId new_focus = GetFocusedNodeId(context_state);
	const std::lock_guard lock(context_state.snapshot_mutex);
	if (context_state.focused_node_id == new_focus)
		return false;
	context_state.focused_node_id = new_focus;
	return true;
}

std::vector<AccessibilityNodeId> AccessibilityBridge::CollectVisibleDocumentNodeIds(
	const ContextState& context_state) const
{
	std::vector<AccessibilityNodeId> result;
	result.reserve(context_state.documents.size());
	for (int index = 0; index < context_state.context.GetNumDocuments(); ++index)
	{
		ElementDocument* current_document = context_state.context.GetDocument(index);
		const auto tracked = std::find_if(context_state.documents.begin(), context_state.documents.end(),
			[current_document](const ObserverPtr<Element>& candidate) { return candidate == current_document; });
		if (tracked == context_state.documents.end() || !current_document || !current_document->IsVisible(true))
			continue;

		const ElementAccessibilityState* state = GetElementAccessibilityState(current_document);
		if (state && state->GetNodeId() != 0 && FindNodeSnapshot(context_state, state->GetNodeId()))
			result.push_back(state->GetNodeId());
	}
	return result;
}

void AccessibilityBridge::InitialiseAccessKit(ContextState& context_state)
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (context_state.accesskit_adapter)
		return;

	context_state.accesskit_adapter = accesskit_unix_adapter_new(HandleAccessKitActivation, &context_state,
		HandleAccessKitAction, &context_state, HandleAccessKitDeactivation, &context_state);
	accesskit_unix_adapter_update_window_focus_state(
		context_state.accesskit_adapter, context_state.window_focused);
#endif
}

void AccessibilityBridge::PublishAccessKitUpdate(ContextState& context_state)
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (context_state.accesskit_adapter)
		accesskit_unix_adapter_update_if_active(
			context_state.accesskit_adapter, HandleAccessKitUpdate, &context_state);
#endif
}

accesskit_node* AccessibilityBridge::BuildAccessKitNode(const NodeSnapshot& snapshot_node) const
{
	accesskit_node* node = accesskit_node_new(ToAccessKitRole(snapshot_node.role));
	if (!snapshot_node.name.empty())
		accesskit_node_set_label(node, snapshot_node.name.c_str());
	if (!snapshot_node.description.empty())
		accesskit_node_set_description(node, snapshot_node.description.c_str());
	if (!snapshot_node.value.empty() && (snapshot_node.role == "combo-box" || snapshot_node.role == "slider"))
		accesskit_node_set_value(node, snapshot_node.value.c_str());
	if (snapshot_node.has_url)
		accesskit_node_set_url(node, snapshot_node.url.c_str());
	if (!snapshot_node.relations.labelled_by.empty())
		accesskit_node_set_labelled_by(node, snapshot_node.relations.labelled_by.size(), snapshot_node.relations.labelled_by.data());
	if (!snapshot_node.relations.described_by.empty())
		accesskit_node_set_described_by(node, snapshot_node.relations.described_by.size(), snapshot_node.relations.described_by.data());
	if (!snapshot_node.relations.controls.empty())
		accesskit_node_set_controls(node, snapshot_node.relations.controls.size(), snapshot_node.relations.controls.data());
	if (!snapshot_node.relations.owns.empty())
		accesskit_node_set_owns(node, snapshot_node.relations.owns.size(), snapshot_node.relations.owns.data());
	if (snapshot_node.level != 0)
		accesskit_node_set_level(node, snapshot_node.level);
	if (snapshot_node.has_bounds)
	{
		const accesskit_rect bounds = {double(snapshot_node.bounds.Left()), double(snapshot_node.bounds.Top()),
			double(snapshot_node.bounds.Right()), double(snapshot_node.bounds.Bottom())};
		accesskit_node_set_bounds(node, bounds);
	}
	if (snapshot_node.role == "checkbox" || snapshot_node.role == "radio-button")
		accesskit_node_set_toggled(node, snapshot_node.is_checked ? ACCESSKIT_TOGGLED_TRUE : ACCESSKIT_TOGGLED_FALSE);
	if (snapshot_node.role == "radio-button")
	{
		if (!snapshot_node.radio_group.empty())
			accesskit_node_set_radio_group(node, snapshot_node.radio_group.size(), snapshot_node.radio_group.data());
		if (snapshot_node.size_of_set != 0)
			accesskit_node_set_position_in_set(node, snapshot_node.position_in_set);
	}
	if (snapshot_node.role == "radio-group" && snapshot_node.size_of_set != 0)
		accesskit_node_set_size_of_set(node, snapshot_node.size_of_set);
	if ((snapshot_node.role == "list-item" || snapshot_node.role == "menu-item") && snapshot_node.size_of_set != 0)
	{
		accesskit_node_set_position_in_set(node, snapshot_node.position_in_set);
		accesskit_node_set_size_of_set(node, snapshot_node.size_of_set);
	}
	if (snapshot_node.table.has_row_index)
		accesskit_node_set_row_index(node, snapshot_node.table.row_index);
	if (snapshot_node.table.has_column_index)
		accesskit_node_set_column_index(node, snapshot_node.table.column_index);
	if (snapshot_node.table.row_count != 0)
		accesskit_node_set_row_count(node, snapshot_node.table.row_count);
	if (snapshot_node.table.column_count != 0)
		accesskit_node_set_column_count(node, snapshot_node.table.column_count);
	if (snapshot_node.role == "slider" && snapshot_node.has_numeric_value)
	{
		const auto& numeric = snapshot_node.GetNumericData();
		accesskit_node_set_numeric_value(node, numeric.value);
		accesskit_node_set_min_numeric_value(node, numeric.minimum);
		accesskit_node_set_max_numeric_value(node, numeric.maximum);
		accesskit_node_set_numeric_value_step(node, numeric.step);
		accesskit_node_set_orientation(node,
			snapshot_node.is_vertical ? ACCESSKIT_ORIENTATION_VERTICAL : ACCESSKIT_ORIENTATION_HORIZONTAL);
	}
	if (snapshot_node.role == "progress-indicator" && snapshot_node.has_numeric_value)
	{
		accesskit_node_set_numeric_value(node, snapshot_node.GetNumericData().value);
		accesskit_node_set_min_numeric_value(node, snapshot_node.GetNumericData().minimum);
		accesskit_node_set_max_numeric_value(node, snapshot_node.GetNumericData().maximum);
		accesskit_node_set_read_only(node);
	}
	if (snapshot_node.role == "combo-box")
	{
		if (!snapshot_node.value.empty())
			accesskit_node_set_value(node, snapshot_node.value.c_str());
		accesskit_node_set_has_popup(node, ACCESSKIT_HAS_POPUP_LISTBOX);
		if (snapshot_node.has_expanded)
			accesskit_node_set_expanded(node, snapshot_node.is_expanded);
		if (snapshot_node.active_descendant != 0)
			accesskit_node_set_active_descendant(node, snapshot_node.active_descendant);
	}
	if (snapshot_node.role == "menu-list-option" || snapshot_node.role == "tab")
		accesskit_node_set_selected(node, snapshot_node.is_selected);
	if (IsTextInputRole(snapshot_node.role))
	{
		accesskit_node_set_text_direction(node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);
		if (!snapshot_node.placeholder.empty())
			accesskit_node_set_placeholder(node, snapshot_node.placeholder.c_str());
		if (snapshot_node.has_text_selection)
		{
			const accesskit_text_selection selection = {
				{snapshot_node.GetTextSelectionData().anchor_node_id, snapshot_node.GetTextSelectionData().anchor_offset},
				{snapshot_node.GetTextSelectionData().focus_node_id, snapshot_node.GetTextSelectionData().focus_offset},
			};
			accesskit_node_set_text_selection(node, selection);
		}
	}
	if (snapshot_node.role == "text-run")
	{
		accesskit_node_set_text_direction(node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);
		accesskit_node_set_value(node, snapshot_node.value.c_str());
		static constexpr std::uint8_t empty_character_lengths = 0;
		const std::uint8_t* character_lengths = snapshot_node.character_lengths.empty() ?
			&empty_character_lengths : snapshot_node.character_lengths.data();
		accesskit_node_set_character_lengths(node, snapshot_node.character_lengths.size(), character_lengths);
	}
	if (snapshot_node.has_live)
	{
		const accesskit_live live = snapshot_node.live == LivePoliteness::Polite ? ACCESSKIT_LIVE_POLITE :
			snapshot_node.live == LivePoliteness::Assertive ? ACCESSKIT_LIVE_ASSERTIVE : ACCESSKIT_LIVE_OFF;
		accesskit_node_set_live(node, live);
	}
	if (snapshot_node.is_live_atomic)
		accesskit_node_set_live_atomic(node);
	if (snapshot_node.is_disabled)
		accesskit_node_set_disabled(node);
	if (snapshot_node.has_required && snapshot_node.is_required)
		accesskit_node_set_required(node);
	if (snapshot_node.has_read_only && snapshot_node.is_read_only)
		accesskit_node_set_read_only(node);
	if (snapshot_node.has_invalid)
		accesskit_node_set_invalid(node, static_cast<accesskit_invalid>(snapshot_node.invalid_state));
	if (snapshot_node.has_current)
		accesskit_node_set_aria_current(node, static_cast<accesskit_aria_current>(snapshot_node.current_state));
	if (snapshot_node.has_popup)
		accesskit_node_set_has_popup(node, static_cast<accesskit_has_popup>(snapshot_node.popup_type));
	if (snapshot_node.is_busy)
		accesskit_node_set_busy(node);
	if (snapshot_node.is_modal)
		accesskit_node_set_modal(node);
	if (snapshot_node.has_expanded)
		accesskit_node_set_expanded(node, snapshot_node.is_expanded);
	if (snapshot_node.role == "tab" || snapshot_node.role == "menu-list-option" || snapshot_node.role == "menu-item" ||
		snapshot_node.role == "cell" || snapshot_node.role == "row-header" || snapshot_node.role == "column-header")
		accesskit_node_set_selected(node, snapshot_node.is_selected);
	if ((snapshot_node.role == "button" || snapshot_node.role == "checkbox" || snapshot_node.role == "radio-button" ||
		snapshot_node.role == "tab" || snapshot_node.role == "link") &&
		!snapshot_node.is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
	}
	else if (IsTextInputRole(snapshot_node.role) &&
		!snapshot_node.is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_REPLACE_SELECTED_TEXT);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_SET_TEXT_SELECTION);
	}
	else if (snapshot_node.role == "slider" && !snapshot_node.is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_DECREMENT);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_INCREMENT);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_SET_VALUE);
	}
	else if (snapshot_node.role == "combo-box" && !snapshot_node.is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
		accesskit_node_add_action(
			node, snapshot_node.is_expanded ? ACCESSKIT_ACTION_COLLAPSE : ACCESSKIT_ACTION_EXPAND);
	}
	else if ((snapshot_node.role == "menu-list-option" || snapshot_node.role == "tab" ||
		snapshot_node.role == "menu-item") && !snapshot_node.is_disabled)
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
	else if (snapshot_node.role == "disclosure-triangle" && !snapshot_node.is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
		accesskit_node_add_action(node, snapshot_node.is_expanded ? ACCESSKIT_ACTION_COLLAPSE : ACCESSKIT_ACTION_EXPAND);
	}
	for (const AccessibilityNodeId child_id : snapshot_node.children)
		accesskit_node_push_child(node, child_id);
	return node;
}

accesskit_node* AccessibilityBridge::BuildAccessKitWindowNode(
	const std::vector<AccessibilityNodeId>& child_document_node_ids, AccessibilityNodeId announcement_node_id) const
{
	accesskit_node* node = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
	accesskit_node_set_label(node, "RmlUi");
	for (const AccessibilityNodeId document_node_id : child_document_node_ids)
		accesskit_node_push_child(node, document_node_id);
	if (announcement_node_id != 0)
		accesskit_node_push_child(node, announcement_node_id);
	return node;
}

accesskit_node* AccessibilityBridge::BuildAccessKitAnnouncementNode(const DirectAnnouncement& announcement) const
{
	const bool assertive = announcement.priority == AccessibilityAnnouncementPriority::Assertive;
	accesskit_node* node = accesskit_node_new(assertive ? ACCESSKIT_ROLE_ALERT : ACCESSKIT_ROLE_STATUS);
	accesskit_node_set_label_with_length(node, announcement.message.begin(), announcement.message.size());
	accesskit_node_set_live(node, assertive ? ACCESSKIT_LIVE_ASSERTIVE : ACCESSKIT_LIVE_POLITE);
	accesskit_node_set_live_atomic(node);
	return node;
}

accesskit_tree_update* AccessibilityBridge::BuildAccessKitInitialTree(ContextState& context_state)
{
	const std::lock_guard lock(context_state.snapshot_mutex);
	const std::size_t node_count = context_state.node_snapshots.size() + 1;
	accesskit_tree_update* update =
		accesskit_tree_update_with_capacity_and_focus(node_count, context_state.focused_node_id);

	accesskit_tree* tree = accesskit_tree_new(context_state.window_node_id);
	accesskit_tree_set_toolkit_name(tree, "RmlUi");
	accesskit_tree_update_set_tree(update, tree);

	context_state.published_document_node_ids = context_state.document_node_ids;
	context_state.published_direct_announcement_node_id = 0;
	accesskit_tree_update_push_node(update, context_state.window_node_id,
		BuildAccessKitWindowNode(context_state.published_document_node_ids, 0));

	for (const NodeSnapshot& snapshot_node : context_state.node_snapshots)
		accesskit_tree_update_push_node(update, snapshot_node.id, BuildAccessKitNode(snapshot_node));

	return update;
}

accesskit_tree_update* AccessibilityBridge::BuildAccessKitUpdate(ContextState& context_state)
{
	const std::lock_guard lock(context_state.snapshot_mutex);
	const std::size_t announcement_node_count = context_state.pending_direct_announcement ? 1 : 0;
	const AccessibilityNodeId announcement_node_id = context_state.pending_direct_announcement ?
		context_state.pending_direct_announcement->node_id : context_state.published_direct_announcement_node_id;
	const bool window_node_changed = context_state.document_node_ids != context_state.published_document_node_ids ||
		announcement_node_id != context_state.published_direct_announcement_node_id;
	accesskit_tree_update* update =
		accesskit_tree_update_with_capacity_and_focus(
			context_state.pending_node_update_ids.size() + announcement_node_count + std::size_t(window_node_changed),
			context_state.focused_node_id);
	for (const AccessibilityNodeId node_id : context_state.pending_node_update_ids)
	{
		const NodeSnapshot* snapshot_node = FindNodeSnapshot(context_state, node_id);
		if (snapshot_node)
			accesskit_tree_update_push_node(update, snapshot_node->id, BuildAccessKitNode(*snapshot_node));
	}

	if (window_node_changed)
	{
		accesskit_tree_update_push_node(update, context_state.window_node_id,
			BuildAccessKitWindowNode(context_state.document_node_ids, announcement_node_id));
		context_state.published_document_node_ids = context_state.document_node_ids;
		context_state.published_direct_announcement_node_id = announcement_node_id;
	}
	if (context_state.pending_direct_announcement)
	{
		accesskit_tree_update_push_node(update, context_state.pending_direct_announcement->node_id,
			BuildAccessKitAnnouncementNode(*context_state.pending_direct_announcement));
		context_state.direct_announcement_update_built = true;
	}
	return update;
}

accesskit_tree_update* AccessibilityBridge::HandleAccessKitActivation(void* userdata)
{
	ContextState& context_state = *static_cast<ContextState*>(userdata);
	accesskit_tree_update* initial_tree = context_state.bridge.BuildAccessKitInitialTree(context_state);
	context_state.accesskit_active.store(true);
	return initial_tree;
}

accesskit_tree_update* AccessibilityBridge::HandleAccessKitUpdate(void* userdata)
{
	ContextState& context_state = *static_cast<ContextState*>(userdata);
	return context_state.bridge.BuildAccessKitUpdate(context_state);
}

void AccessibilityBridge::HandleAccessKitAction(accesskit_action_request* request, void* userdata)
{
	ContextState& context_state = *static_cast<ContextState*>(userdata);
	AccessibilityBridge& bridge = context_state.bridge;
	PendingAction pending_action;
	pending_action.target = request->target_node;

	if (request->action == ACCESSKIT_ACTION_FOCUS)
		pending_action.type = PendingActionType::Focus;
	else if (request->action == ACCESSKIT_ACTION_CLICK)
		pending_action.type = PendingActionType::Click;
	else if (request->action == ACCESSKIT_ACTION_EXPAND)
		pending_action.type = PendingActionType::Expand;
	else if (request->action == ACCESSKIT_ACTION_COLLAPSE)
		pending_action.type = PendingActionType::Collapse;
	else if (request->action == ACCESSKIT_ACTION_DECREMENT)
		pending_action.type = PendingActionType::Decrement;
	else if (request->action == ACCESSKIT_ACTION_INCREMENT)
		pending_action.type = PendingActionType::Increment;
	else if (request->action == ACCESSKIT_ACTION_SET_VALUE && request->data.has_value &&
		request->data.value.tag == ACCESSKIT_ACTION_DATA_NUMERIC_VALUE)
	{
		pending_action.type = PendingActionType::SetValue;
		pending_action.numeric_value = request->data.value.numeric_value;
	}
	else if (request->action == ACCESSKIT_ACTION_REPLACE_SELECTED_TEXT && request->data.has_value &&
		request->data.value.tag == ACCESSKIT_ACTION_DATA_VALUE && request->data.value.value != nullptr)
	{
		pending_action.type = PendingActionType::ReplaceSelectedText;
		pending_action.text = request->data.value.value;
	}
	else if (request->action == ACCESSKIT_ACTION_SET_TEXT_SELECTION && request->data.has_value &&
		request->data.value.tag == ACCESSKIT_ACTION_DATA_SET_TEXT_SELECTION)
	{
		pending_action.type = PendingActionType::SetTextSelection;
		pending_action.selection_anchor_node = request->data.value.set_text_selection.anchor.node;
		pending_action.selection_focus_node = request->data.value.set_text_selection.focus.node;
		pending_action.selection_anchor = request->data.value.set_text_selection.anchor.character_index;
		pending_action.selection_focus = request->data.value.set_text_selection.focus.character_index;
	}
	else
	{
		accesskit_action_request_free(request);
		return;
	}

	bool wake_host = false;
	{
		const std::lock_guard lock(context_state.pending_action_mutex);
		// The transition from empty to non-empty is sufficient to coalesce wake-ups. Swapping the
		// queue during processing makes the next concurrently queued action responsible for waking again.
		wake_host = context_state.pending_actions.empty();
		context_state.pending_actions.push_back(std::move(pending_action));
	}

	accesskit_action_request_free(request);
	if (wake_host && bridge.wake_callback)
	{
		try
		{
			bridge.wake_callback(&context_state.public_interface);
		}
		catch (...)
		{
			// Never allow an application exception to unwind through AccessKit's
			// C callback boundary (and, on Unix, into Rust).
			Log::Message(Log::LT_ERROR, "The accessibility wake callback threw an exception.");
		}
	}
}

void AccessibilityBridge::HandleAccessKitDeactivation(void* userdata)
{
	ContextState& context_state = *static_cast<ContextState*>(userdata);
	context_state.accesskit_active.store(false);
	const std::lock_guard lock(context_state.snapshot_mutex);
	context_state.published_document_node_ids.clear();
	context_state.published_direct_announcement_node_id = 0;
}

} // namespace Rml
