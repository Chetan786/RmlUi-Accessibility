#include "ElementAccessibilityState.h"

#include "AccessibleElement.h"
#include "AccessibilityBridge.h"
#include "AccessibleElementFormControlInput.h"
#include "AccessibleElementFormControlSelect.h"
#include "AccessibleElementFormControlTextArea.h"
#include "Detail/ContextAccessibilityState.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Elements/ElementForm.h>
#include <RmlUi/Core/Elements/ElementProgress.h>
#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>
#include <cmath>

namespace Rml {

namespace {

const String state_query_event = "__rmlui_accessibility_state_query";
const String state_query_result = "result";

} // namespace

ElementAccessibilityState::ElementAccessibilityState(Element& element) : owner_element(element)
{
	owner_element.AddEventListener(state_query_event, this);
}

ElementAccessibilityState::~ElementAccessibilityState()
{
	if (node_id != 0)
		Unbind();
	if (registered_document)
		registered_document->UnregisterElementState(*this);
	owner_element.RemoveEventListener(state_query_event, this);
}

void ElementAccessibilityState::SetDefaultRole(String role)
{
	const Detail::AccessibilityRole role_value = Detail::ParseAccessibilityRole(role);
	if (default_role == role_value)
		return;
	default_role = role_value;
	MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void ElementAccessibilityState::MarkDirty(AccessibilityDirtyFlag flags)
{
	if (node_id == 0 || flags == AccessibilityDirtyFlag::None)
		return;
	if (HasAnyAccessibilityDirtyFlag(flags, AccessibilityDirtyFlag::Subtree) && registered_document)
	{
		registered_document->accessibility_relations_dirty = true;
		registered_document->radio_groups_dirty = true;
	}
	dirty_flags |= flags;
	if (dirty_link.previous_next)
		return;
	if (registered_document && registered_document->context_state)
		registered_document->context_state->QueueDirtyElement(*this);
}

void ElementAccessibilityState::InvalidateRadioGroupMembership()
{
	if (registered_document)
		registered_document->InvalidateRadioGroups();
}

void ElementAccessibilityState::OnChildAdd(Element* child)
{
	if (child == &owner_element)
	{
		RegisterWithOwnerDocument();
		return;
	}
	if (node_id == 0 || !child || !owner_element.Contains(child))
		return;

	if (registered_document)
		registered_document->BindSubtree(*child);
	MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Semantics);
}

void ElementAccessibilityState::RegisterWithOwnerDocument()
{
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(owner_element.GetOwnerDocument());
	DocumentAccessibilityState* document_state =
		accessible_document ? &accessible_document->GetDocumentAccessibilityState() : nullptr;
	if (document_state == registered_document)
		return;
	if (registered_document)
		registered_document->UnregisterElementState(*this);
	if (document_state)
		document_state->RegisterElementState(*this);
}

void ElementAccessibilityState::Bind()
{
	if (node_id != 0)
		return;
	if (!registered_document || !registered_document->context_state)
		return;

	node_id = registered_document->context_state->bridge.next_node_id++;
	registered_document->bound_elements.push_back(this);
	MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Geometry |
		AccessibilityDirtyFlag::Children);
}

void ElementAccessibilityState::Unbind()
{
	if (node_id == 0)
		return;
	if (registered_document)
	{
		registered_document->RemoveRelationSource(&owner_element, true);
		registered_document->DestroyRelations(*this);
		std::erase(registered_document->bound_elements, this);
	}
	RemoveFromDirtyQueue();
	if (registered_document && registered_document->context_state)
	{
		Detail::ContextAccessibilityState& context_state = *registered_document->context_state;
		context_state.removed_node_ids.push_back(node_id);
		for (const AccessibilityNodeId text_run_node_id : text_run_node_ids)
			context_state.removed_node_ids.push_back(text_run_node_id);
		if (document_text_run_node_id != 0)
			context_state.removed_node_ids.push_back(document_text_run_node_id);
	}
	dirty_flags = AccessibilityDirtyFlag::None;
	node_id = 0;
	text_run_node_ids.clear();
	document_text_run_node_id = 0;
}

void ElementAccessibilityState::RemoveFromDirtyQueue()
{
	if (registered_document && registered_document->context_state)
		registered_document->context_state->RemoveDirtyElement(*this);
	else
		RMLUI_ASSERT(!dirty_link.previous_next);
}

ElementAccessibilityState* ElementAccessibilityState::Discover(Element& element)
{
	ElementAccessibilityState* result = nullptr;
	Dictionary parameters;
	parameters[state_query_result] = static_cast<void*>(&result);
	element.DispatchEvent(state_query_event, parameters, false, false);
	return result;
}

void ElementAccessibilityState::ProcessEvent(Event& event)
{
	if (event.GetCurrentElement() != &owner_element)
		return;
	auto** result = static_cast<ElementAccessibilityState**>(
		event.GetParameter<void*>(state_query_result, nullptr));
	if (result)
		*result = this;
}

void ElementAccessibilityState::OnChildRemove(Element* child)
{
	if (node_id == 0 || !child || child == &owner_element || !owner_element.Contains(child))
		return;

	if (registered_document)
		registered_document->UnbindSubtree(*child);
	MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Semantics);
}


namespace {

int GetNumAccessibilityChildren(const Element& element)
{
	// RmlUi's select popup is a non-DOM implementation child. It still represents
	// the control's accessible options, unlike the implementation children of most controls.
	return element.GetNumChildren(element.GetTagName() == "select");
}

Element* GetRadioGroupScope(ElementFormControlInput& input)
{
	Element* ancestor = input.GetParentNode();
	while (ancestor && !rmlui_dynamic_cast<ElementForm*>(ancestor))
		ancestor = ancestor->GetParentNode();
	return ancestor ? ancestor : input.GetOwnerDocument();
}

String GetAccessibleTextValue(const ElementFormControlInput& input)
{
	const String& value = input.GetValue();
	if (input.GetAttribute<String>("type", "text") != "password")
		return value;

	// Password input uses AccessKit's password role, but some AT-SPI clients
	// still expose the text-run value. Preserve its character count and UTF-8
	// boundaries while ensuring that the underlying password is never exported.
	return String(StringUtilities::LengthUTF8(value), '*');
}
Detail::NodeSnapshot BuildTextRunNode(AccessibilityNodeId node_id, String value)
{
	Detail::NodeSnapshot node;
	node.id = node_id;
	node.role = Detail::AccessibilityRole::TextRun;
	node.value = std::move(value);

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

} // namespace

ElementAccessibilityState* ElementAccessibilityState::Find(Element& element)
{
	ElementDocument* owner_document = element.GetOwnerDocument();
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(owner_document);
	return accessible_document ?
		accessible_document->GetDocumentAccessibilityState().FindElementState(element) : nullptr;
}

const ElementAccessibilityState* ElementAccessibilityState::Find(const Element& element)
{
	return Find(const_cast<Element&>(element));
}

Element* ElementAccessibilityState::FindAccessibleAncestor(Element* element)
{
	while (element)
	{
		const ElementAccessibilityState* state = Find(*element);
		if (state && state->node_id != 0 && IsIncludedInAccessibilityTree(*element))
			return element;
		element = element->GetParentNode();
	}
	return nullptr;
}

bool ElementAccessibilityState::IsInVisibleDocument() const
{
	return IsInVisibleDocument(owner_element);
}

bool ElementAccessibilityState::IsAccessibilityHidden(const Element& element)
{
	return element.GetAttribute<bool>("aria-hidden", false);
}

bool ElementAccessibilityState::IsInVisibleDocument(const Element& element)
{
	const ElementDocument* owner_document = element.GetOwnerDocument();
	if (!owner_document || !owner_document->IsVisible(true))
		return false;
	const auto* accessible_document = rmlui_dynamic_cast<const AccessibleElementDocument*>(owner_document);
	const Detail::ContextAccessibilityState* context_state = accessible_document ?
		accessible_document->GetDocumentAccessibilityState().context_state : nullptr;
	if (!context_state)
		return false;
	const auto tracked = std::find_if(context_state->documents.begin(), context_state->documents.end(),
		[owner_document](const ObserverPtr<Element>& candidate) { return candidate == owner_document; });
	return tracked != context_state->documents.end() && element.IsVisible(true);
}

bool ElementAccessibilityState::IsIncludedInAccessibilityTree() const
{
	return IsIncludedInAccessibilityTree(owner_element);
}

bool ElementAccessibilityState::IsIncludedInAccessibilityTree(const Element& element)
{
	const ElementAccessibilityState* state = Find(element);
	return state && state->node_id != 0 && IsInVisibleDocument(element) && !IsAccessibilityHidden(element) &&
		GetRoleValue(element) != Detail::AccessibilityRole::None;
}

bool ElementAccessibilityState::GetBounds(Rectanglef& bounds) const
{
	return ElementUtilities::GetBoundingBox(bounds, &owner_element, BoxArea::Border);
}

bool ElementAccessibilityState::UpdateSnapshots(Vector<AccessibilityNodeId>& changed_node_ids)
{
	Element& element = owner_element;
	if (!IsIncludedInAccessibilityTree())
		return false;
	Detail::ContextAccessibilityState* context_state =
		registered_document ? registered_document->context_state : nullptr;
	if (!context_state)
		return false;

	const Vector<AccessibilityNodeId> old_text_run_node_ids = text_run_node_ids;
	const AccessibilityNodeId old_document_text_run_node_id = document_text_run_node_id;
	Detail::NodeSnapshot node = BuildNodeSnapshot();
	const bool has_text_run = IsTextInputRole(node.role);
	const bool has_document_text_run = IsDocumentTextRole(node.role) &&
		GetPresentationMode(element) == AccessibilityPresentationMode::Document;

	bool changed = context_state->UpdateNodeSnapshot(std::move(node), changed_node_ids);
	if (has_text_run)
	{
		if (auto* input = rmlui_dynamic_cast<ElementFormControlInput*>(&element))
		{
			if (!text_run_node_ids.empty())
			{
				changed |= context_state->UpdateNodeSnapshot(
					BuildTextRunSnapshot(*input, text_run_node_ids.front()), changed_node_ids);
			}
		}
		else if (auto* text_area = rmlui_dynamic_cast<ElementFormControlTextArea*>(&element))
		{
			for (Detail::NodeSnapshot text_run : BuildTextRunSnapshots(*text_area, text_run_node_ids))
			{
				changed |= context_state->UpdateNodeSnapshot(std::move(text_run), changed_node_ids);
			}
		}
	}
	if (has_document_text_run && document_text_run_node_id != 0)
	{
		changed |= context_state->UpdateNodeSnapshot(
			BuildDocumentTextRunSnapshot(document_text_run_node_id), changed_node_ids);
	}
	for (const AccessibilityNodeId old_id : old_text_run_node_ids)
	{
		if (std::find(text_run_node_ids.begin(), text_run_node_ids.end(), old_id) == text_run_node_ids.end())
		{
			changed |= context_state->RemoveNodeSnapshot(old_id);
		}
	}
	if (old_document_text_run_node_id != 0 && old_document_text_run_node_id != document_text_run_node_id)
	{
		changed |= context_state->RemoveNodeSnapshot(old_document_text_run_node_id);
	}
	return changed;
}

Detail::NodeSnapshot ElementAccessibilityState::BuildNodeSnapshot()
{
	RMLUI_ASSERT(registered_document && registered_document->context_state);
	AccessibilityBridge& accessibility_bridge = registered_document->context_state->bridge;
	Element& element = owner_element;
	auto FindElementByNodeId = [this](Element& target, AccessibilityNodeId target_node_id) {
		return registered_document && registered_document->context_state ?
			registered_document->context_state->FindElementByNodeId(target, target_node_id) : nullptr;
	};
	Detail::NodeSnapshot node;
	node.id = node_id;
	node.role = GetRoleValue(element);
	const bool has_document_text_run = IsDocumentTextRole(node.role) &&
		GetPresentationMode(element) == AccessibilityPresentationMode::Document;
	if (has_document_text_run && document_text_run_node_id == 0)
	{
		document_text_run_node_id = accessibility_bridge.next_node_id++;
	}
	else if (!has_document_text_run)
	{
		document_text_run_node_id = 0;
	}
	node.name = GetName(element);
	node.description = GetDescription(element);
	for (const AccessibilityRelation* relation = relations_head; relation; relation = relation->target_link.next)
	{
		Element* source_element = relation->source ? relation->source->element.get() : nullptr;
		const ElementAccessibilityState* source_state = source_element ? Find(*source_element) : nullptr;
		if (!source_state || source_state->node_id == 0)
		{
			continue;
		}
		if (relation->type == AccessibilityRelationType::LabelledBy || relation->type == AccessibilityRelationType::Label)
			node.relations.labelled_by.push_back(source_state->node_id);
		else if (relation->type == AccessibilityRelationType::DescribedBy)
			node.relations.described_by.push_back(source_state->node_id);
		else if (relation->type == AccessibilityRelationType::Controls)
			node.relations.controls.push_back(source_state->node_id);
		else if (relation->type == AccessibilityRelationType::Owns)
			node.relations.owns.push_back(source_state->node_id);
	}
	node.is_disabled = element.GetAttribute<bool>("aria-disabled", false);
	if (element.HasAttribute("aria-required"))
	{
		node.has_required = true;
		node.is_required = element.GetAttribute<bool>("aria-required", false);
	}
	if (element.HasAttribute("aria-readonly"))
	{
		node.has_read_only = true;
		node.is_read_only = element.GetAttribute<bool>("aria-readonly", false);
	}
	const String invalid = element.GetAttribute<String>("aria-invalid", "");
	if (!invalid.empty() && invalid != "false")
	{
		node.has_invalid = true;
		node.invalid_state = invalid == "grammar" ? Detail::InvalidState::Grammar :
			invalid == "spelling" ? Detail::InvalidState::Spelling : Detail::InvalidState::True;
	}
	const String current = element.GetAttribute<String>("aria-current", "");
	if (!current.empty() && current != "false")
	{
		node.has_current = true;
		node.current_state = current == "page" ? Detail::AriaCurrent::Page :
			current == "step" ? Detail::AriaCurrent::Step :
			current == "location" ? Detail::AriaCurrent::Location :
			current == "date" ? Detail::AriaCurrent::Date :
			current == "time" ? Detail::AriaCurrent::Time : Detail::AriaCurrent::True;
	}
	const String popup = element.GetAttribute<String>("aria-haspopup", "");
	if (!popup.empty() && popup != "false")
	{
		node.has_popup = true;
		node.popup_type = popup == "listbox" ? Detail::PopupType::Listbox :
			popup == "tree" ? Detail::PopupType::Tree :
			popup == "grid" ? Detail::PopupType::Grid :
			popup == "dialog" ? Detail::PopupType::Dialog : Detail::PopupType::Menu;
	}
	node.is_busy = element.GetAttribute<bool>("aria-busy", false);
	node.is_modal = element.GetAttribute<bool>("aria-modal", false);
	if (node.role == "link" && element.HasAttribute("href"))
	{
		node.url = element.GetAttribute<String>("href", "");
	}
	const String live = element.GetAttribute<String>("aria-live", "");
	if (live == "off")
	{
		node.has_live = true;
		node.live = Detail::LiveRegionPoliteness::Off;
	}
	else if (live == "polite" || (live.empty() && node.role == "status"))
	{
		node.has_live = true;
		node.live = Detail::LiveRegionPoliteness::Polite;
	}
	else if (live == "assertive" || (live.empty() && node.role == "alert"))
	{
		node.has_live = true;
		node.live = Detail::LiveRegionPoliteness::Assertive;
	}
	const bool default_live_atomic = node.role == "status" || node.role == "alert";
	node.is_live_atomic = element.GetAttribute<bool>("aria-atomic", default_live_atomic);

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
				if (text_run_node_ids.empty())
				{
					text_run_node_ids.push_back(accessibility_bridge.next_node_id++);
				}

				int selection_start = 0;
				int selection_end = 0;
				input->GetSelection(&selection_start, &selection_end, nullptr);
				if (HasTextSelection())
				{
					selection_start = GetTextSelectionAnchor();
					selection_end = GetTextSelectionFocus();
				}
				const std::size_t character_count = StringUtilities::LengthUTF8(input->GetValue());
				auto& selection = node.EnsureTextSelectionData();
				selection.anchor_node_id = text_run_node_ids.front();
				selection.focus_node_id = selection.anchor_node_id;
				selection.anchor_offset = std::min(std::size_t(std::max(selection_start, 0)), character_count);
				selection.focus_offset = std::min(std::size_t(std::max(selection_end, 0)), character_count);
			}
			else if (node.role == "slider")
			{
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
				element.GetAttribute<bool>("aria-checked", false) : element.HasAttribute("checked");
		else if (IsSingleLineTextInputRole(node.role))
			node.placeholder = element.GetAttribute<String>("placeholder", "");
	}
	else if (node.role == "multiline-text-input")
	{
		if (auto* text_area = rmlui_dynamic_cast<ElementFormControlTextArea*>(&element))
		{
			node.is_disabled = node.is_disabled || text_area->IsDisabled();
			const String& value = text_area->GetValue();
			const std::size_t newline_count = std::count(value.begin(), value.end(), '\n');
			// AccessKit represents document-end with an empty trailing text run.
			const std::size_t line_count = newline_count +
				((value.empty() || value.back() == '\n') ? 1 : 2);
			while (text_run_node_ids.size() < line_count)
			{
				text_run_node_ids.push_back(accessibility_bridge.next_node_id++);
			}
			text_run_node_ids.resize(line_count);

			int selection_start = 0;
			int selection_end = 0;
			text_area->GetSelection(&selection_start, &selection_end, nullptr);
			if (HasTextSelection())
			{
				selection_start = GetTextSelectionAnchor();
				selection_end = GetTextSelectionFocus();
			}
			const std::size_t character_count = StringUtilities::LengthUTF8(text_area->GetValue());
			auto& selection = node.EnsureTextSelectionData();
			selection.anchor_offset = std::min(std::size_t(std::max(selection_start, 0)), character_count);
			selection.focus_offset = std::min(std::size_t(std::max(selection_end, 0)), character_count);
			const auto get_position = [&](std::size_t offset) {
				if (offset == StringUtilities::LengthUTF8(value) && !value.empty() && value.back() != '\n')
					return std::pair{text_run_node_ids.size() - 1, std::size_t(0)};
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
			auto [anchor_line, anchor_offset] = get_position(selection.anchor_offset);
			auto [focus_line, focus_offset] = get_position(selection.focus_offset);
			anchor_line = std::min(anchor_line, text_run_node_ids.size() - 1);
			focus_line = std::min(focus_line, text_run_node_ids.size() - 1);
			selection.anchor_node_id = text_run_node_ids[anchor_line];
			selection.focus_node_id = text_run_node_ids[focus_line];
			selection.anchor_offset = anchor_offset;
			selection.focus_offset = focus_offset;
			node.placeholder = text_area->GetAttribute<String>("placeholder", "");
		}
	}
	else if (node.role == "progress-indicator")
	{
		if (auto* progress = rmlui_dynamic_cast<ElementProgress*>(&element))
		{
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
					node.value = GetText(*option, true);
					if (node.is_expanded)
					{
						if (const ElementAccessibilityState* option_state = Find(*option))
							node.active_descendant = option_state->node_id;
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
				if (sibling && GetRoleValue(*sibling) == node.role)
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
				if (sibling && GetRoleValue(*sibling) == "row")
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
				const Detail::AccessibilityRole sibling_role = sibling ?
					GetRoleValue(*sibling) : Detail::AccessibilityRole::None;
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
	if (element.HasAttribute("aria-selected"))
		node.is_selected = element.GetAttribute<bool>("aria-selected", node.is_selected);
	if (element.HasAttribute("aria-expanded"))
	{
		node.has_expanded = true;
		node.is_expanded = element.GetAttribute<bool>("aria-expanded", false);
	}
	if (element.HasAttribute("aria-valuenow"))
	{
		auto& numeric = node.EnsureNumericData();
		numeric.value = element.GetAttribute<double>("aria-valuenow", 0.0);
	}
	if (element.HasAttribute("aria-valuemin"))
	{
		auto& numeric = node.EnsureNumericData();
		numeric.minimum = element.GetAttribute<double>("aria-valuemin", numeric.minimum);
	}
	if (element.HasAttribute("aria-valuemax"))
	{
		auto& numeric = node.EnsureNumericData();
		numeric.maximum = element.GetAttribute<double>("aria-valuemax", numeric.maximum);
	}
	if (element.HasAttribute("aria-valuetext"))
	{
		node.value = element.GetAttribute<String>("aria-valuetext", "");
	}
	node.has_bounds = GetBounds(node.bounds);

	AppendSnapshotChildren(element, node.children);
	if (node.role == "document" && GetPresentationMode(element) == AccessibilityPresentationMode::Document)
		AppendDocumentTextRunChildren(element, node.children);
	if (node.role == "radio-group")
	{
		for (AccessibilityNodeId child_id : node.children)
		{
			Element* child = FindElementByNodeId(element, child_id);
			if (child && GetRoleValue(*child) == "radio-button")
				++node.size_of_set;
		}
	}
	if (IsTextInputRole(node.role))
	{
		node.text_run_node_ids = text_run_node_ids;
		node.children.insert(node.children.end(), text_run_node_ids.begin(), text_run_node_ids.end());
	}
	return node;
}

void ElementAccessibilityState::AddRadioGroupMetadata(
	ElementFormControlInput& input, Detail::NodeSnapshot& node) const
{
	Element* const scope = GetRadioGroupScope(input);
	if (!scope)
		return;

	ElementList inputs;
	ElementUtilities::GetElementsByTagName(inputs, scope, "input");
	const String& group_name = input.GetName();
	for (Element* candidate_element : inputs)
	{
		auto* candidate = rmlui_dynamic_cast<ElementFormControlInput*>(candidate_element);
		if (!candidate || candidate->GetAttribute<String>("type", "text") != "radio" ||
			candidate->GetName() != group_name || GetRadioGroupScope(*candidate) != scope ||
			!IsIncludedInAccessibilityTree(*candidate))
		{
			continue;
		}

		const ElementAccessibilityState* state = Find(*candidate);
		if (!state || state->node_id == 0)
			continue;
		if (candidate == &input)
			node.position_in_set = node.radio_group.size();
		node.radio_group.push_back(state->node_id);
	}
	node.size_of_set = node.radio_group.size();
}

Detail::NodeSnapshot ElementAccessibilityState::BuildDocumentTextRunSnapshot(
	AccessibilityNodeId text_run_node_id) const
{
	String value = GetText(false);
	// Document-mode runs represent block-level semantic elements. Delimit them
	// so consumers can expose useful line boundaries while concatenating the
	// direct runs into the document's read-only text stream.
	value += "\n";
	Detail::NodeSnapshot node = BuildTextRunNode(text_run_node_id, std::move(value));
	node.has_bounds = GetBounds(node.bounds);
	return node;
}

Detail::NodeSnapshot ElementAccessibilityState::BuildTextRunSnapshot(
	ElementFormControlInput& input, AccessibilityNodeId text_run_node_id) const
{
	return BuildTextRunNode(text_run_node_id, GetAccessibleTextValue(input));
}

Vector<Detail::NodeSnapshot> ElementAccessibilityState::BuildTextRunSnapshots(
	ElementFormControlTextArea& text_area, const Vector<AccessibilityNodeId>& node_ids) const
{
	Vector<Detail::NodeSnapshot> result;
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
		const int start_byte = StringUtilities::ConvertCharacterOffsetToByteOffset(value, int(line_start_character));
		const int end_byte = StringUtilities::ConvertCharacterOffsetToByteOffset(value, int(line_end_character));
		result.push_back(BuildTextRunNode(node_ids[line_index++],
			value.substr(std::size_t(start_byte), std::size_t(end_byte - start_byte))));
		line_start_character = line_end_character;
		character = line_end;
	}
	return result;
}

void ElementAccessibilityState::AppendSnapshotChildren(
	Element& element, Vector<AccessibilityNodeId>& children) const
{
	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child || !IsInVisibleDocument(*child))
			continue;

		if (IsIncludedInAccessibilityTree(*child))
		{
			if (const ElementAccessibilityState* state = Find(*child); state && state->node_id != 0)
				children.push_back(state->node_id);
		}
		else
		{
			AppendSnapshotChildren(*child, children);
		}
	}
}

void ElementAccessibilityState::AppendDocumentTextRunChildren(
	Element& element, Vector<AccessibilityNodeId>& children)
{
	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child || !IsInVisibleDocument(*child))
			continue;

		const Detail::AccessibilityRole role = GetRoleValue(*child);
		if (IsDocumentTextRole(role))
		{
			if (ElementAccessibilityState* state = Find(*child))
			{
				if (state->document_text_run_node_id == 0)
				{
					RMLUI_ASSERT(registered_document && registered_document->context_state);
					state->document_text_run_node_id =
						registered_document->context_state->bridge.next_node_id++;
				}
				children.push_back(state->document_text_run_node_id);
			}
		}
		AppendDocumentTextRunChildren(*child, children);
	}
}

String ElementAccessibilityState::GetRole() const
{
	return String(Detail::GetAccessibilityRoleName(GetRoleValue()));
}

Detail::AccessibilityRole ElementAccessibilityState::GetRoleValue() const
{
	return GetRoleValue(owner_element);
}

String ElementAccessibilityState::GetName() const
{
	return GetName(owner_element);
}

String ElementAccessibilityState::GetDescription() const
{
	return GetDescription(owner_element);
}

String ElementAccessibilityState::GetText(bool include_hidden) const
{
	return GetText(owner_element, include_hidden);
}

String ElementAccessibilityState::GetRole(const Element& element)
{
	return String(Detail::GetAccessibilityRoleName(GetRoleValue(element)));
}

Detail::AccessibilityRole ElementAccessibilityState::GetRoleValue(const Element& element)
{
	const String explicit_role = element.GetAttribute<String>("role", "");
	if (!explicit_role.empty())
		return Detail::ParseAccessibilityRole(explicit_role);
	if (element.GetTagName() == "th" && element.GetAttribute<String>("scope", "col") == "row")
		return Detail::AccessibilityRole::RowHeader;
	if (const ElementAccessibilityState* state = Find(element);
		state && state->default_role != Detail::AccessibilityRole::None)
		return state->default_role;

	const String& tag = element.GetTagName();
	if (tag == "body")
		return GetPresentationMode(element) == AccessibilityPresentationMode::Document ?
			Detail::AccessibilityRole::Document : Detail::AccessibilityRole::Application;
	if (tag == "button")
		return Detail::AccessibilityRole::Button;
	if (tag == "input" && (element.GetAttribute<String>("type", "text") == "button" ||
		element.GetAttribute<String>("type", "text") == "submit"))
		return Detail::AccessibilityRole::Button;
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "checkbox")
		return Detail::AccessibilityRole::Checkbox;
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "radio")
		return Detail::AccessibilityRole::RadioButton;
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "range")
		return Detail::AccessibilityRole::Slider;
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "text")
		return Detail::AccessibilityRole::TextInput;
	if (tag == "input" && element.GetAttribute<String>("type", "text") == "password")
		return Detail::AccessibilityRole::PasswordInput;
	if (tag == "textarea")
		return Detail::AccessibilityRole::MultilineTextInput;
	if (tag == "img")
	{
		const String alt = element.GetAttribute<String>("alt", "");
		const String label = element.GetAttribute<String>("aria-label", "");
		return (!alt.empty() || !label.empty()) ? Detail::AccessibilityRole::Image : Detail::AccessibilityRole::None;
	}
	if (tag == "progress" || tag == "progressbar")
		return Detail::AccessibilityRole::ProgressIndicator;
	if (tag == "select")
		return Detail::AccessibilityRole::ComboBox;
	if (tag == "selectbox")
		return Detail::AccessibilityRole::MenuListPopup;
	if (tag == "option")
		return Detail::AccessibilityRole::MenuListOption;
	if (tag == "tabs")
		return Detail::AccessibilityRole::TabList;
	if (tag == "tab")
		return Detail::AccessibilityRole::Tab;
	if (tag == "panel")
		return Detail::AccessibilityRole::TabPanel;
	if (tag == "p")
		return Detail::AccessibilityRole::Paragraph;
	if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6')
		return Detail::AccessibilityRole::Heading;

	return Detail::AccessibilityRole::None;
}

AccessibilityPresentationMode ElementAccessibilityState::GetPresentationMode(const Element& element)
{
	const auto* accessible_document = rmlui_dynamic_cast<const AccessibleElementDocument*>(element.GetOwnerDocument());
	return accessible_document ? accessible_document->GetPresentationMode() : AccessibilityPresentationMode::Application;
}

String ElementAccessibilityState::GetName(const Element& element)
{
	const String explicit_name = element.GetAttribute<String>("aria-label", "");
	if (!explicit_name.empty())
		return explicit_name;

	bool has_relation = false;
	String related_name = GetRelationText(element, AccessibilityRelationType::LabelledBy, has_relation);
	if (has_relation)
		return related_name;

	related_name = GetRelationText(element, AccessibilityRelationType::Label, has_relation);
	if (has_relation)
		return related_name;

	const Detail::AccessibilityRole role = GetRoleValue(element);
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
			if (child && GetRoleValue(*child) == "figure-caption")
				return GetText(*child, true);
		}
	}
	if (role != "heading" && role != "paragraph" && role != "button" && role != "status" && role != "alert" &&
		role != "menu-list-option" && role != "tab" && role != "link" && role != "list-item" && role != "legend" &&
		role != "caption" && role != "cell" && role != "row-header" && role != "column-header" &&
		role != "figure-caption" && role != "menu-item" && role != "description-list" && role != "disclosure-triangle")
		return {};
	return GetText(element);
}

String ElementAccessibilityState::GetDescription(const Element& element)
{
	const String explicit_description = element.GetAttribute<String>("aria-description", "");
	if (!explicit_description.empty())
		return explicit_description;

	bool has_relation = false;
	String description = GetRelationText(element, AccessibilityRelationType::DescribedBy, has_relation);
	return has_relation ? description : String{};
}

String ElementAccessibilityState::GetRelationText(
	const Element& element, AccessibilityRelationType type, bool& has_relation)
{
	has_relation = false;
	String result;
	const ElementAccessibilityState* state = Find(element);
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

		String source_text = GetText(*source_element);
		if (source_text.empty())
			continue;
		if (!result.empty())
			result += ' ';
		result += source_text;
	}
	return result;
}

String ElementAccessibilityState::GetText(const Element& element, bool include_hidden)
{
	String raw_text;
	AppendText(element, &element, raw_text, include_hidden);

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

void ElementAccessibilityState::AppendText(
	const Element& element, const Element* name_root, String& text, bool include_hidden)
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		const Element* child = element.GetChild(i);
		if (!child || (!include_hidden && !IsInVisibleDocument(*child)))
			continue;

		if (const auto* text_element = rmlui_dynamic_cast<const ElementText*>(child))
		{
			text += text_element->GetText();
			continue;
		}

		if (child != name_root && GetRoleValue(*child) != Detail::AccessibilityRole::None)
			continue;

		AppendText(*child, name_root, text, include_hidden);
	}
}

} // namespace Rml
