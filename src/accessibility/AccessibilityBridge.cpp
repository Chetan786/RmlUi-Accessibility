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

int GetNumAccessibilityChildren(const Element& element)
{
	// RmlUi's select popup is a non-DOM implementation child. It still represents
	// the control's accessible options, unlike the implementation children of most controls.
	return element.GetNumChildren(element.GetTagName() == "select");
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
	ElementFormControlTextArea& text_area, AccessibilityNodeId container_node_id,
	const Vector<AccessibilityNodeId>& text_run_node_ids,
	AccessibilityNodeId node_id, std::size_t run_offset, std::size_t& result)
{
	const String& value = text_area.GetValue();
	const std::size_t character_count = StringUtilities::LengthUTF8(value);
	// Some AT-SPI implementations address the text container itself rather than
	// the text run containing the position. In that case the offset is already
	// relative to the complete textarea value.
	if (node_id == container_node_id || node_id == 0)
	{
		result = std::min(run_offset, character_count);
		return true;
	}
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

accesskit_role ToAccessKitRole(Detail::AccessibilityRole role)
{
	switch (role)
	{
	case Detail::AccessibilityRole::Document: return ACCESSKIT_ROLE_DOCUMENT;
	case Detail::AccessibilityRole::Application: return ACCESSKIT_ROLE_APPLICATION;
	case Detail::AccessibilityRole::Heading: return ACCESSKIT_ROLE_HEADING;
	case Detail::AccessibilityRole::Image: return ACCESSKIT_ROLE_IMAGE;
	case Detail::AccessibilityRole::Link: return ACCESSKIT_ROLE_LINK;
	case Detail::AccessibilityRole::List: return ACCESSKIT_ROLE_LIST;
	case Detail::AccessibilityRole::ListItem: return ACCESSKIT_ROLE_LIST_ITEM;
	case Detail::AccessibilityRole::Separator: return ACCESSKIT_ROLE_SPLITTER;
	case Detail::AccessibilityRole::Group: return ACCESSKIT_ROLE_GROUP;
	case Detail::AccessibilityRole::Legend: return ACCESSKIT_ROLE_LEGEND;
	case Detail::AccessibilityRole::Table: return ACCESSKIT_ROLE_TABLE;
	case Detail::AccessibilityRole::Caption: return ACCESSKIT_ROLE_CAPTION;
	case Detail::AccessibilityRole::Row: return ACCESSKIT_ROLE_ROW;
	case Detail::AccessibilityRole::Cell: return ACCESSKIT_ROLE_CELL;
	case Detail::AccessibilityRole::RowHeader: return ACCESSKIT_ROLE_ROW_HEADER;
	case Detail::AccessibilityRole::ColumnHeader: return ACCESSKIT_ROLE_COLUMN_HEADER;
	case Detail::AccessibilityRole::RowGroup: return ACCESSKIT_ROLE_ROW_GROUP;
	case Detail::AccessibilityRole::Main: return ACCESSKIT_ROLE_MAIN;
	case Detail::AccessibilityRole::Navigation: return ACCESSKIT_ROLE_NAVIGATION;
	case Detail::AccessibilityRole::Section: return ACCESSKIT_ROLE_SECTION;
	case Detail::AccessibilityRole::Article: return ACCESSKIT_ROLE_ARTICLE;
	case Detail::AccessibilityRole::Complementary: return ACCESSKIT_ROLE_COMPLEMENTARY;
	case Detail::AccessibilityRole::Header: return ACCESSKIT_ROLE_HEADER;
	case Detail::AccessibilityRole::Footer: return ACCESSKIT_ROLE_FOOTER;
	case Detail::AccessibilityRole::Figure: return ACCESSKIT_ROLE_FIGURE;
	case Detail::AccessibilityRole::FigureCaption: return ACCESSKIT_ROLE_FIGURE_CAPTION;
	case Detail::AccessibilityRole::Form: return ACCESSKIT_ROLE_FORM;
	case Detail::AccessibilityRole::Menu: return ACCESSKIT_ROLE_MENU;
	case Detail::AccessibilityRole::MenuItem: return ACCESSKIT_ROLE_MENU_ITEM;
	case Detail::AccessibilityRole::DescriptionList: return ACCESSKIT_ROLE_DESCRIPTION_LIST;
	case Detail::AccessibilityRole::DisclosureTriangle: return ACCESSKIT_ROLE_DISCLOSURE_TRIANGLE;
	case Detail::AccessibilityRole::Paragraph: return ACCESSKIT_ROLE_PARAGRAPH;
	case Detail::AccessibilityRole::Button: return ACCESSKIT_ROLE_BUTTON;
	case Detail::AccessibilityRole::Checkbox: return ACCESSKIT_ROLE_CHECK_BOX;
	case Detail::AccessibilityRole::RadioButton: return ACCESSKIT_ROLE_RADIO_BUTTON;
	case Detail::AccessibilityRole::RadioGroup: return ACCESSKIT_ROLE_RADIO_GROUP;
	case Detail::AccessibilityRole::Slider: return ACCESSKIT_ROLE_SLIDER;
	case Detail::AccessibilityRole::ProgressIndicator: return ACCESSKIT_ROLE_PROGRESS_INDICATOR;
	case Detail::AccessibilityRole::TextInput: return ACCESSKIT_ROLE_TEXT_INPUT;
	case Detail::AccessibilityRole::PasswordInput: return ACCESSKIT_ROLE_PASSWORD_INPUT;
	case Detail::AccessibilityRole::MultilineTextInput: return ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT;
	case Detail::AccessibilityRole::TextRun: return ACCESSKIT_ROLE_TEXT_RUN;
	case Detail::AccessibilityRole::Status: return ACCESSKIT_ROLE_STATUS;
	case Detail::AccessibilityRole::Alert: return ACCESSKIT_ROLE_ALERT;
	case Detail::AccessibilityRole::ComboBox: return ACCESSKIT_ROLE_COMBO_BOX;
	case Detail::AccessibilityRole::MenuListPopup: return ACCESSKIT_ROLE_MENU_LIST_POPUP;
	case Detail::AccessibilityRole::MenuListOption: return ACCESSKIT_ROLE_MENU_LIST_OPTION;
	case Detail::AccessibilityRole::Tab: return ACCESSKIT_ROLE_TAB;
	case Detail::AccessibilityRole::TabList: return ACCESSKIT_ROLE_TAB_LIST;
	case Detail::AccessibilityRole::TabPanel: return ACCESSKIT_ROLE_TAB_PANEL;
	case Detail::AccessibilityRole::None:
	case Detail::AccessibilityRole::GenericContainer: return ACCESSKIT_ROLE_GENERIC_CONTAINER;
	}
	return ACCESSKIT_ROLE_GENERIC_CONTAINER;
}


} // namespace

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
}

Detail::ContextAccessibilityState* AccessibilityBridge::GetContextState(Context& context)
{
	const auto iterator = context_states.find(&context);
	return iterator != context_states.end() ? &iterator->second : nullptr;
}

const Detail::ContextAccessibilityState* AccessibilityBridge::GetContextState(const Context& context) const
{
	const auto iterator = context_states.find(const_cast<Context*>(&context));
	return iterator != context_states.end() ? &iterator->second : nullptr;
}

AccessibilityContext* AccessibilityBridge::GetAccessibilityContext(Context& context)
{
	Detail::ContextAccessibilityState* context_state = GetContextState(context);
	return context_state ? &context_state->public_interface : nullptr;
}

const AccessibilityContext* AccessibilityBridge::GetAccessibilityContext(const Context& context) const
{
	const Detail::ContextAccessibilityState* context_state = GetContextState(context);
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
		iterator->second.InitialiseAccessKit();
}

void AccessibilityBridge::OnContextDestroy(Context* context)
{
	if (!context)
		return;
	const auto iterator = context_states.find(context);
	if (iterator == context_states.end())
		return;

	Detail::ContextAccessibilityState& context_state = iterator->second;
	while (!context_state.documents.empty())
	{
		auto* document = rmlui_dynamic_cast<ElementDocument*>(context_state.documents.back().get());
		if (!document)
		{
			context_state.documents.pop_back();
			continue;
		}
		context_state.RemoveDocument(*document);
	}
	while (context_state.dirty_head)
		context_state.RemoveDirtyElement(*context_state.dirty_head);
	context_states.erase(iterator);
}

void Detail::ContextAccessibilityState::AddDocument(ElementDocument& new_document)
{
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(&new_document);
	if (!accessible_document)
	{
		Log::Message(Log::LT_WARNING,
			"AccessibilityBridge ignored document '%s': document class must derive from AccessibleElementDocument.",
			new_document.GetSourceURL().c_str());
		return;
	}

	if (new_document.GetContext() != &context)
	{
		Log::Message(Log::LT_WARNING,
			"AccessibilityBridge ignored document '%s': its RmlUi context is not tracked.",
			new_document.GetSourceURL().c_str());
		return;
	}

	const auto existing = std::find_if(documents.begin(), documents.end(),
		[accessible_document](const ObserverPtr<Element>& item) { return item == accessible_document; });
	if (existing != documents.end())
		return;

	documents.push_back(accessible_document->GetObserverPtr());
	DocumentAccessibilityState& document_state = accessible_document->GetDocumentAccessibilityState();
	document_state.context_state = this;
	document_state.observed_title = new_document.GetTitle();
	document_state.BindSubtree(new_document);
	document_state.accessibility_relations_dirty = true;
	document_state.radio_groups_dirty = true;
}

void Detail::ContextAccessibilityState::RemoveDocument(ElementDocument& removed_document)
{
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(&removed_document);
	if (!accessible_document)
		return;
	DocumentAccessibilityState& document_state = accessible_document->GetDocumentAccessibilityState();
	if (document_state.context_state != this)
		return;

	const auto item = std::find_if(documents.begin(), documents.end(),
		[&removed_document](const ObserverPtr<Element>& candidate) {
			return candidate == &removed_document;
		});
	if (item == documents.end())
		return;

	documents.erase(item);
	accessible_document->ClearAccessibilityRelations();

	document_state.UnbindSubtree(*accessible_document);
	document_state.accessibility_relations_dirty = false;
	document_state.radio_groups_dirty = false;
	document_state.observed_title.clear();
	RMLUI_ASSERT(document_state.bound_elements.empty());
	RMLUI_ASSERT(document_state.tracked_text_elements.empty());
	RMLUI_ASSERT(document_state.relation_sources.empty());

	bool tree_changed = false;
	{
		const std::lock_guard lock(snapshot_mutex);
		for (const AccessibilityNodeId node_id : removed_node_ids)
			tree_changed |= RemoveNodeSnapshot(node_id);
		removed_node_ids.clear();
		RefreshVisibleDocumentNodeIds();
		tree_changed |= document_node_ids != published_document_node_ids;
	}
	const bool focus_changed = UpdateFocusedNodeId();
	if (tree_changed || focus_changed)
		PublishAccessKitUpdate();
	{
		const std::lock_guard lock(snapshot_mutex);
		pending_node_update_ids.clear();
	}

	{
		const std::lock_guard lock(pending_action_mutex);
		std::erase_if(pending_actions, [this](const PendingAction& action) {
			return FindNodeSnapshot(action.target) == nullptr;
		});
	}
	document_state.context_state = nullptr;
}

void AccessibilityBridge::OnDocumentLoad(ElementDocument* loaded_document)
{
	if (loaded_document)
	{
		if (Context* context = loaded_document->GetContext())
		{
			if (Detail::ContextAccessibilityState* context_state = GetContextState(*context))
				context_state->AddDocument(*loaded_document);
		}
	}
}

void AccessibilityBridge::OnDocumentUnload(ElementDocument* unloaded_document)
{
	if (unloaded_document)
	{
		if (Context* context = unloaded_document->GetContext())
		{
			if (Detail::ContextAccessibilityState* context_state = GetContextState(*context))
				context_state->RemoveDocument(*unloaded_document);
		}
	}
}

int AccessibilityBridge::GetEventClasses()
{
	return Plugin::EVT_BASIC | Plugin::EVT_DOCUMENT | Plugin::EVT_ELEMENT;
}

void AccessibilityBridge::OnElementDestroy(Element* destroyed_element)
{
	if (destroyed_element)
	{
		ElementDocument* owner_document = destroyed_element->GetOwnerDocument();
		if (auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(owner_document))
			accessible_document->GetDocumentAccessibilityState().RemoveRelationSource(destroyed_element, true);
	}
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
			auto* document = rmlui_dynamic_cast<ElementDocument*>(context_state.documents.back().get());
			if (!document)
				context_state.documents.pop_back();
			else
				context_state.RemoveDocument(*document);
		}
	}
	context_states.clear();
}

void Detail::ContextAccessibilityState::SetWindowFocus(bool is_focused)
{
	window_focused = is_focused;

#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_update_window_focus_state(accesskit_adapter, is_focused);
#endif
}

bool Detail::ContextAccessibilityState::Announce(
	StringView message, AccessibilityAnnouncementPriority priority)
{
	if (message.empty())
		return false;

#if defined(RMLUI_ACCESSKIT_UNIX)
	InitialiseAccessKit();
	{
		const std::lock_guard lock(snapshot_mutex);
		pending_direct_announcement = DirectAnnouncement{bridge.next_node_id++, String(message), priority};
		direct_announcement_update_built = false;
	}

	PublishAccessKitUpdate();

	bool submitted = false;
	{
		const std::lock_guard lock(snapshot_mutex);
		submitted = direct_announcement_update_built;
		pending_direct_announcement.reset();
		direct_announcement_update_built = false;
	}

	const int log_message_length = static_cast<int>(
		std::min(message.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
	Log::Message(Log::LT_DEBUG, "Accessibility direct announcement (%s, submitted=%s): \"%.*s\"",
		priority == AccessibilityAnnouncementPriority::Assertive ? "assertive" : "polite", submitted ? "true" : "false",
		log_message_length, message.begin());
	return submitted;
#else
	(void)priority;
	return false;
#endif
}

bool Detail::ContextAccessibilityState::ProcessPendingActions()
{
	{
		const std::lock_guard lock(pending_action_mutex);
		RMLUI_ASSERT(processing_actions.empty());
		processing_actions.swap(pending_actions);
	}

	bool handled_action = false;
	for (const PendingAction& action : processing_actions)
	{
		Element* target = nullptr;
		for (const ObserverPtr<Element>& document : documents)
		{
			if (document)
				target = FindElementByNodeId(*document.get(), action.target);
			if (target)
				break;
		}
		ElementAccessibilityState* target_state = target ? ElementAccessibilityState::Find(*target) : nullptr;
		if (!target_state || !target_state->IsIncludedInAccessibilityTree())
			continue;

		switch (action.type)
		{
		case PendingActionType::Focus:
			handled_action |= target->Focus(true);
			break;
		case PendingActionType::Click:
			target->Click();
			handled_action = true;
			break;
		case PendingActionType::Expand:
			if (auto* select = rmlui_dynamic_cast<ElementFormControlSelect*>(target); select && !select->IsDisabled())
			{
				select->ShowSelectBox();
				handled_action = true;
			}
			else if (target_state->GetRoleValue() == "disclosure-triangle" &&
				!target->GetAttribute<bool>("aria-expanded", false))
			{
				target->Click();
				handled_action = true;
			}
			break;
		case PendingActionType::Collapse:
			if (auto* select = rmlui_dynamic_cast<ElementFormControlSelect*>(target); select && !select->IsDisabled())
			{
				select->HideSelectBox();
				handled_action = true;
			}
			else if (target_state->GetRoleValue() == "disclosure-triangle" &&
				target->GetAttribute<bool>("aria-expanded", false))
			{
				target->Click();
				handled_action = true;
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
					if (ElementAccessibilityState* state = ElementAccessibilityState::Find(*input))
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
				ElementAccessibilityState* text_state = ElementAccessibilityState::Find(*text_area);
				const bool anchor_valid = text_state && ConvertTextRunOffsetToTextAreaOffset(
					*text_area, text_state->node_id, text_state->text_run_node_ids,
					action.selection_anchor_node, action.selection_anchor, anchor);
				const bool focus_valid = text_state && ConvertTextRunOffsetToTextAreaOffset(
					*text_area, text_state->node_id, text_state->text_run_node_ids,
					action.selection_focus_node, action.selection_focus, focus);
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

	processing_actions.clear();
	return handled_action;
}

void Detail::ContextAccessibilityState::Update()
{
	Vector<Element*> affected_elements;
	Vector<AccessibilityNodeId> inaccessible_node_ids;
	if (documents.empty())
		return;

	for (const ObserverPtr<Element>& document : documents)
	{
		auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(document.get());
		if (!accessible_document)
			continue;
		DocumentAccessibilityState& document_state = accessible_document->GetDocumentAccessibilityState();

		if (document_state.observed_title != accessible_document->GetTitle())
		{
			document_state.observed_title = accessible_document->GetTitle();
			if (ElementAccessibilityState* state = ElementAccessibilityState::Find(*accessible_document))
				state->MarkDirty(AccessibilityDirtyFlag::Semantics);
		}

		if (accessible_document->GetPresentationMode() == AccessibilityPresentationMode::Document)
		{
			for (ElementAccessibilityState* state : document_state.bound_elements)
			{
				if (state && IsDocumentTextRole(state->GetRoleValue()) &&
					state->document_text_run_node_id == 0)
				state->document_text_run_node_id = bridge.next_node_id++;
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
				if (state && state->GetRoleValue() == "radio-button")
					state->MarkDirty(AccessibilityDirtyFlag::Semantics);
			}
			document_state.radio_groups_dirty = false;
		}

		accessible_document->CollectChangedTextElements(affected_elements);
	}

	while (dirty_head)
	{
		ElementAccessibilityState& state = *dirty_head;
		const AccessibilityDirtyFlag dirty_flags = state.dirty_flags;
		RemoveDirtyElement(state);
		state.dirty_flags = AccessibilityDirtyFlag::None;

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Presentation))
		{
			// AT-SPI (and some other consumers) cache the interfaces exposed by
			// an object path. Replace the document node when its presentation
			// role changes so Document mode gets a fresh Text interface.
			removed_node_ids.push_back(state.node_id);
			state.node_id = bridge.next_node_id++;
			if (DocumentAccessibilityState* document_state = state.registered_document)
			{
				for (ElementAccessibilityState* bound_state : document_state->bound_elements)
					if (bound_state)
						affected_elements.push_back(&bound_state->owner_element);
			}
		}

		if (HasAnyAccessibilityDirtyFlag(
				dirty_flags, AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree))
		{
			if (DocumentAccessibilityState* document_state = state.registered_document)
			{
				document_state->InvalidateDependents(
					state.owner_element, HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Subtree));
			}
		}

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Children))
		{
			if (Element* ancestor = ElementAccessibilityState::FindAccessibleAncestor(&state.owner_element))
				affected_elements.push_back(ancestor);
		}

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Subtree))
		{
			if (Element* ancestor = ElementAccessibilityState::FindAccessibleAncestor(state.owner_element.GetParentNode()))
				affected_elements.push_back(ancestor);
			if (DocumentAccessibilityState* document_state = state.registered_document)
				document_state->ReconcileAccessibleSubtree(
					state.owner_element, affected_elements, inaccessible_node_ids);
		}

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Semantics) &&
			!state.IsIncludedInAccessibilityTree())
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
		const std::lock_guard lock(snapshot_mutex);
		for (const AccessibilityNodeId node_id : removed_node_ids)
			tree_changed |= RemoveNodeSnapshot(node_id);
		removed_node_ids.clear();

		for (const AccessibilityNodeId node_id : inaccessible_node_ids)
			tree_changed |= RemoveNodeSnapshot(node_id);

		pending_node_update_ids.clear();
		for (Element* element : affected_elements)
		{
			if (ElementAccessibilityState* state = ElementAccessibilityState::Find(*element))
				tree_changed |= state->UpdateSnapshots(pending_node_update_ids);
		}
		for (const ObserverPtr<Element>& document : documents)
		{
			if (auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(document.get()))
				tree_changed |= accessible_document->CollectChangedGeometry(pending_node_update_ids);
		}
		RefreshVisibleDocumentNodeIds();
		tree_changed |= document_node_ids != published_document_node_ids;

#if defined(RMLUI_ACCESSIBILITY_DEBUG_LOG_UPDATES)
		if (tree_changed)
			LogUpdate(pending_node_update_ids);
#endif
	}

	const bool focus_changed = UpdateFocusedNodeId();
	InitialiseAccessKit();
	if (tree_changed || focus_changed)
		PublishAccessKitUpdate();
	{
		const std::lock_guard lock(snapshot_mutex);
		pending_node_update_ids.clear();
	}
}

bool Detail::NodeSnapshot::IsEquivalentTo(const NodeSnapshot& other) const
{
	return id == other.id && role == other.role && name == other.name && description == other.description &&
		value == other.value && placeholder == other.placeholder && level == other.level &&
		role_data == other.role_data && is_vertical == other.is_vertical &&
		has_bounds == other.has_bounds && (!has_bounds || bounds == other.bounds) &&
		is_checked == other.is_checked && is_disabled == other.is_disabled &&
		has_expanded == other.has_expanded && is_expanded == other.is_expanded &&
		is_selected == other.is_selected && has_required == other.has_required &&
		is_required == other.is_required && has_read_only == other.has_read_only &&
		is_read_only == other.is_read_only && has_invalid == other.has_invalid &&
		invalid_state == other.invalid_state && has_current == other.has_current &&
		current_state == other.current_state && has_popup == other.has_popup &&
		popup_type == other.popup_type && is_busy == other.is_busy && is_modal == other.is_modal &&
		url == other.url && active_descendant == other.active_descendant &&
		relations.labelled_by == other.relations.labelled_by && relations.described_by == other.relations.described_by &&
		relations.controls == other.relations.controls && relations.owns == other.relations.owns &&
		has_live == other.has_live && live == other.live &&
		is_live_atomic == other.is_live_atomic &&
		position_in_set == other.position_in_set && size_of_set == other.size_of_set &&
		table.has_row_index == other.table.has_row_index && table.has_column_index == other.table.has_column_index &&
		table.row_index == other.table.row_index && table.column_index == other.table.column_index && table.row_count == other.table.row_count &&
		table.column_count == other.table.column_count && character_lengths == other.character_lengths &&
		radio_group == other.radio_group && children == other.children;
}

Detail::NodeSnapshot* Detail::ContextAccessibilityState::FindNodeSnapshot(AccessibilityNodeId node_id)
{
	const auto iterator = std::find_if(node_snapshots.begin(), node_snapshots.end(),
		[node_id](const NodeSnapshot& node) { return node.id == node_id; });
	return iterator != node_snapshots.end() ? &*iterator : nullptr;
}

const Detail::NodeSnapshot* Detail::ContextAccessibilityState::FindNodeSnapshot(
	AccessibilityNodeId node_id) const
{
	const auto iterator = std::find_if(node_snapshots.begin(), node_snapshots.end(),
		[node_id](const NodeSnapshot& node) { return node.id == node_id; });
	return iterator != node_snapshots.end() ? &*iterator : nullptr;
}

bool Detail::ContextAccessibilityState::UpdateNodeSnapshot(
	NodeSnapshot node, Vector<AccessibilityNodeId>& changed_node_ids)
{
	auto iterator = std::find_if(node_snapshots.begin(), node_snapshots.end(),
		[&node](const NodeSnapshot& existing) { return existing.id == node.id; });
	if (iterator != node_snapshots.end() && iterator->IsEquivalentTo(node))
		return false;

	if (iterator == node_snapshots.end())
		node_snapshots.push_back(node);
	else
		*iterator = node;
	if (std::find(changed_node_ids.begin(), changed_node_ids.end(), node.id) == changed_node_ids.end())
		changed_node_ids.push_back(node.id);
	return true;
}

bool Detail::ContextAccessibilityState::RemoveNodeSnapshot(AccessibilityNodeId node_id)
{
	std::erase(pending_node_update_ids, node_id);
	return std::erase_if(node_snapshots,
			   [node_id](const NodeSnapshot& node) { return node.id == node_id; }) != 0;
}


void Detail::ContextAccessibilityState::LogUpdate(
	const Vector<AccessibilityNodeId>& changed_node_ids) const
{
	Log::Message(Log::LT_DEBUG, "Accessibility tree updated (%zu changed nodes, %zu total):",
		changed_node_ids.size(), node_snapshots.size());
	for (const AccessibilityNodeId node_id : changed_node_ids)
	{
		const NodeSnapshot* node = FindNodeSnapshot(node_id);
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
			const char* live = node->live == LiveRegionPoliteness::Polite ? "polite" :
				node->live == LiveRegionPoliteness::Assertive ? "assertive" : "off";
			state += CreateString(" live=%s atomic=%s", live, node->is_live_atomic ? "true" : "false");
		}
		Log::Message(Log::LT_DEBUG, "  node=%llu role=%s name=\"%s\" description=\"%s\"%s bounds=%s children=[%s]",
			static_cast<unsigned long long>(node->id), Detail::GetAccessibilityRoleName(node->role),
			node->name.c_str(), node->description.c_str(),
			state.c_str(), bounds.c_str(), child_ids.c_str());
	}
}

Element* Detail::ContextAccessibilityState::FindElementByNodeId(
	Element& element, AccessibilityNodeId node_id) const
{
	if (const ElementAccessibilityState* state = ElementAccessibilityState::Find(element); state)
	{
		if (state->node_id == node_id)
			return &element;
		// Text runs are represented by AccessKit child nodes, but are not RmlUi
		// elements. Resolve actions targeting one of those runs to its textarea.
		if (std::find(state->text_run_node_ids.begin(), state->text_run_node_ids.end(), node_id) !=
			state->text_run_node_ids.end())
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

AccessibilityNodeId Detail::ContextAccessibilityState::GetFocusedNodeId() const
{
	Element* element = context.GetFocusElement();
	while (element)
	{
		const ElementAccessibilityState* state = ElementAccessibilityState::Find(*element);
		if (state && state->IsIncludedInAccessibilityTree())
			return state->node_id;
		element = element->GetParentNode();
	}

	return window_node_id;
}

bool Detail::ContextAccessibilityState::UpdateFocusedNodeId()
{
	const AccessibilityNodeId new_focus = GetFocusedNodeId();
	const std::lock_guard lock(snapshot_mutex);
	if (focused_node_id == new_focus)
		return false;
	focused_node_id = new_focus;
	return true;
}

void Detail::ContextAccessibilityState::RefreshVisibleDocumentNodeIds()
{
	document_node_ids.clear();
	document_node_ids.reserve(documents.size());
	for (int index = 0; index < context.GetNumDocuments(); ++index)
	{
		ElementDocument* current_document = context.GetDocument(index);
		const auto tracked = std::find_if(documents.begin(), documents.end(),
			[current_document](const ObserverPtr<Element>& candidate) { return candidate == current_document; });
		if (tracked == documents.end() || !current_document || !current_document->IsVisible(true))
			continue;

		const ElementAccessibilityState* state = ElementAccessibilityState::Find(*current_document);
		if (state && state->node_id != 0 && FindNodeSnapshot(state->node_id))
			document_node_ids.push_back(state->node_id);
	}
}

void Detail::ContextAccessibilityState::InitialiseAccessKit()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		return;

	accesskit_adapter = accesskit_unix_adapter_new(HandleAccessKitActivation, this,
		HandleAccessKitAction, this, HandleAccessKitDeactivation, this);
	accesskit_unix_adapter_update_window_focus_state(accesskit_adapter, window_focused);
#endif
}

void Detail::ContextAccessibilityState::PublishAccessKitUpdate()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_update_if_active(accesskit_adapter, HandleAccessKitUpdate, this);
#endif
}

accesskit_node* Detail::NodeSnapshot::BuildAccessKitNode() const
{
	accesskit_node* node = accesskit_node_new(ToAccessKitRole(role));
	if (!name.empty())
		accesskit_node_set_label(node, name.c_str());
	if (!description.empty())
		accesskit_node_set_description(node, description.c_str());
	if (!value.empty() && (role == "combo-box" || role == "slider"))
		accesskit_node_set_value(node, value.c_str());
	if (!url.empty())
		accesskit_node_set_url(node, url.c_str());
	if (!relations.labelled_by.empty())
		accesskit_node_set_labelled_by(node, relations.labelled_by.size(), relations.labelled_by.data());
	if (!relations.described_by.empty())
		accesskit_node_set_described_by(node, relations.described_by.size(), relations.described_by.data());
	if (!relations.controls.empty())
		accesskit_node_set_controls(node, relations.controls.size(), relations.controls.data());
	if (!relations.owns.empty())
		accesskit_node_set_owns(node, relations.owns.size(), relations.owns.data());
	if (level != 0)
		accesskit_node_set_level(node, level);
	if (has_bounds)
	{
		const accesskit_rect accesskit_bounds = {double(bounds.Left()), double(bounds.Top()),
			double(bounds.Right()), double(bounds.Bottom())};
		accesskit_node_set_bounds(node, accesskit_bounds);
	}
	if (role == "checkbox" || role == "radio-button")
		accesskit_node_set_toggled(node, is_checked ? ACCESSKIT_TOGGLED_TRUE : ACCESSKIT_TOGGLED_FALSE);
	if (role == "radio-button")
	{
		if (!radio_group.empty())
			accesskit_node_set_radio_group(node, radio_group.size(), radio_group.data());
		if (size_of_set != 0)
			accesskit_node_set_position_in_set(node, position_in_set);
	}
	if (role == "radio-group" && size_of_set != 0)
		accesskit_node_set_size_of_set(node, size_of_set);
	if ((role == "list-item" || role == "menu-item") && size_of_set != 0)
	{
		accesskit_node_set_position_in_set(node, position_in_set);
		accesskit_node_set_size_of_set(node, size_of_set);
	}
	if (table.has_row_index)
		accesskit_node_set_row_index(node, table.row_index);
	if (table.has_column_index)
		accesskit_node_set_column_index(node, table.column_index);
	if (table.row_count != 0)
		accesskit_node_set_row_count(node, table.row_count);
	if (table.column_count != 0)
		accesskit_node_set_column_count(node, table.column_count);
	if (role == "slider" && HasNumericData())
	{
		const auto& numeric = GetNumericData();
		accesskit_node_set_numeric_value(node, numeric.value);
		accesskit_node_set_min_numeric_value(node, numeric.minimum);
		accesskit_node_set_max_numeric_value(node, numeric.maximum);
		accesskit_node_set_numeric_value_step(node, numeric.step);
		accesskit_node_set_orientation(node,
			is_vertical ? ACCESSKIT_ORIENTATION_VERTICAL : ACCESSKIT_ORIENTATION_HORIZONTAL);
	}
	if (role == "progress-indicator" && HasNumericData())
	{
		accesskit_node_set_numeric_value(node, GetNumericData().value);
		accesskit_node_set_min_numeric_value(node, GetNumericData().minimum);
		accesskit_node_set_max_numeric_value(node, GetNumericData().maximum);
		accesskit_node_set_read_only(node);
	}
	if (role == "combo-box")
	{
		if (!value.empty())
			accesskit_node_set_value(node, value.c_str());
		accesskit_node_set_has_popup(node, ACCESSKIT_HAS_POPUP_LISTBOX);
		if (has_expanded)
			accesskit_node_set_expanded(node, is_expanded);
		if (active_descendant != 0)
			accesskit_node_set_active_descendant(node, active_descendant);
	}
	if (role == "menu-list-option" || role == "tab")
		accesskit_node_set_selected(node, is_selected);
	if (IsTextInputRole(role))
	{
		accesskit_node_set_text_direction(node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);
		if (!placeholder.empty())
			accesskit_node_set_placeholder(node, placeholder.c_str());
		if (HasTextSelectionData())
		{
			const accesskit_text_selection selection = {
				{GetTextSelectionData().anchor_node_id, GetTextSelectionData().anchor_offset},
				{GetTextSelectionData().focus_node_id, GetTextSelectionData().focus_offset},
			};
			accesskit_node_set_text_selection(node, selection);
		}
	}
	if (role == "text-run")
	{
		accesskit_node_set_text_direction(node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);
		accesskit_node_set_value(node, value.c_str());
		static constexpr std::uint8_t empty_character_lengths = 0;
		const std::uint8_t* character_length_data = character_lengths.empty() ?
			&empty_character_lengths : character_lengths.data();
		accesskit_node_set_character_lengths(node, character_lengths.size(), character_length_data);
	}
	if (has_live)
	{
		const accesskit_live accesskit_live_value = live == LiveRegionPoliteness::Polite ? ACCESSKIT_LIVE_POLITE :
			live == LiveRegionPoliteness::Assertive ? ACCESSKIT_LIVE_ASSERTIVE : ACCESSKIT_LIVE_OFF;
		accesskit_node_set_live(node, accesskit_live_value);
	}
	if (is_live_atomic)
		accesskit_node_set_live_atomic(node);
	if (is_disabled)
		accesskit_node_set_disabled(node);
	if (has_required && is_required)
		accesskit_node_set_required(node);
	if (has_read_only && is_read_only)
		accesskit_node_set_read_only(node);
	if (has_invalid)
		accesskit_node_set_invalid(node, static_cast<accesskit_invalid>(invalid_state));
	if (has_current)
		accesskit_node_set_aria_current(node, static_cast<accesskit_aria_current>(current_state));
	if (has_popup)
		accesskit_node_set_has_popup(node, static_cast<accesskit_has_popup>(popup_type));
	if (is_busy)
		accesskit_node_set_busy(node);
	if (is_modal)
		accesskit_node_set_modal(node);
	if (has_expanded)
		accesskit_node_set_expanded(node, is_expanded);
	if (role == "tab" || role == "menu-list-option" || role == "menu-item" ||
		role == "cell" || role == "row-header" || role == "column-header")
		accesskit_node_set_selected(node, is_selected);
	if ((role == "button" || role == "checkbox" || role == "radio-button" ||
		role == "tab" || role == "link") &&
		!is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
	}
	else if (IsTextInputRole(role) &&
		!is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_REPLACE_SELECTED_TEXT);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_SET_TEXT_SELECTION);
	}
	else if (role == "slider" && !is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_DECREMENT);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_INCREMENT);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_SET_VALUE);
	}
	else if (role == "combo-box" && !is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
		accesskit_node_add_action(
			node, is_expanded ? ACCESSKIT_ACTION_COLLAPSE : ACCESSKIT_ACTION_EXPAND);
	}
	else if ((role == "menu-list-option" || role == "tab" ||
		role == "menu-item") && !is_disabled)
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
	else if (role == "disclosure-triangle" && !is_disabled)
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
		accesskit_node_add_action(node, is_expanded ? ACCESSKIT_ACTION_COLLAPSE : ACCESSKIT_ACTION_EXPAND);
	}
	for (const AccessibilityNodeId child_id : children)
		accesskit_node_push_child(node, child_id);
	return node;
}

static accesskit_node* BuildAccessKitWindowNode(
	const Vector<AccessibilityNodeId>& child_document_node_ids, AccessibilityNodeId announcement_node_id)
{
	accesskit_node* node = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
	accesskit_node_set_label(node, "RmlUi");
	for (const AccessibilityNodeId document_node_id : child_document_node_ids)
		accesskit_node_push_child(node, document_node_id);
	if (announcement_node_id != 0)
		accesskit_node_push_child(node, announcement_node_id);
	return node;
}

static accesskit_node* BuildAccessKitAnnouncementNode(const Detail::DirectAnnouncement& announcement)
{
	const bool assertive = announcement.priority == AccessibilityAnnouncementPriority::Assertive;
	accesskit_node* node = accesskit_node_new(assertive ? ACCESSKIT_ROLE_ALERT : ACCESSKIT_ROLE_STATUS);
	accesskit_node_set_label_with_length(node, announcement.message.data(), announcement.message.size());
	accesskit_node_set_live(node, assertive ? ACCESSKIT_LIVE_ASSERTIVE : ACCESSKIT_LIVE_POLITE);
	accesskit_node_set_live_atomic(node);
	return node;
}

accesskit_tree_update* Detail::ContextAccessibilityState::BuildAccessKitInitialTree()
{
	const std::lock_guard lock(snapshot_mutex);
	const std::size_t node_count = node_snapshots.size() + 1;
	accesskit_tree_update* update =
		accesskit_tree_update_with_capacity_and_focus(node_count, focused_node_id);

	accesskit_tree* tree = accesskit_tree_new(window_node_id);
	accesskit_tree_set_toolkit_name(tree, "RmlUi");
	accesskit_tree_update_set_tree(update, tree);

	published_document_node_ids = document_node_ids;
	published_direct_announcement_node_id = 0;
	accesskit_tree_update_push_node(update, window_node_id,
		BuildAccessKitWindowNode(published_document_node_ids, 0));

	for (const NodeSnapshot& snapshot_node : node_snapshots)
		accesskit_tree_update_push_node(update, snapshot_node.id, snapshot_node.BuildAccessKitNode());

	return update;
}

accesskit_tree_update* Detail::ContextAccessibilityState::BuildAccessKitUpdate()
{
	const std::lock_guard lock(snapshot_mutex);
	const std::size_t announcement_node_count = pending_direct_announcement ? 1 : 0;
	const AccessibilityNodeId announcement_node_id = pending_direct_announcement ?
		pending_direct_announcement->node_id : published_direct_announcement_node_id;
	const bool window_node_changed = document_node_ids != published_document_node_ids ||
		announcement_node_id != published_direct_announcement_node_id;
	accesskit_tree_update* update =
		accesskit_tree_update_with_capacity_and_focus(
			pending_node_update_ids.size() + announcement_node_count + std::size_t(window_node_changed),
			focused_node_id);
	for (const AccessibilityNodeId node_id : pending_node_update_ids)
	{
		const NodeSnapshot* snapshot_node = FindNodeSnapshot(node_id);
		if (snapshot_node)
			accesskit_tree_update_push_node(update, snapshot_node->id, snapshot_node->BuildAccessKitNode());
	}

	if (window_node_changed)
	{
		accesskit_tree_update_push_node(update, window_node_id,
			BuildAccessKitWindowNode(document_node_ids, announcement_node_id));
		published_document_node_ids = document_node_ids;
		published_direct_announcement_node_id = announcement_node_id;
	}
	if (pending_direct_announcement)
	{
		accesskit_tree_update_push_node(update, pending_direct_announcement->node_id,
			BuildAccessKitAnnouncementNode(*pending_direct_announcement));
		direct_announcement_update_built = true;
	}
	return update;
}

accesskit_tree_update* Detail::ContextAccessibilityState::HandleAccessKitActivation(void* userdata)
{
	ContextAccessibilityState& context_state = *static_cast<ContextAccessibilityState*>(userdata);
	accesskit_tree_update* initial_tree = context_state.BuildAccessKitInitialTree();
	context_state.accesskit_active.store(true);
	return initial_tree;
}

accesskit_tree_update* Detail::ContextAccessibilityState::HandleAccessKitUpdate(void* userdata)
{
	ContextAccessibilityState& context_state = *static_cast<ContextAccessibilityState*>(userdata);
	return context_state.BuildAccessKitUpdate();
}

void Detail::ContextAccessibilityState::HandleAccessKitAction(
	accesskit_action_request* request, void* userdata)
{
	ContextAccessibilityState& context_state = *static_cast<ContextAccessibilityState*>(userdata);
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

void Detail::ContextAccessibilityState::HandleAccessKitDeactivation(void* userdata)
{
	ContextAccessibilityState& context_state = *static_cast<ContextAccessibilityState*>(userdata);
	context_state.accesskit_active.store(false);
	const std::lock_guard lock(context_state.snapshot_mutex);
	context_state.published_document_node_ids.clear();
	context_state.published_direct_announcement_node_id = 0;
}

} // namespace Rml
