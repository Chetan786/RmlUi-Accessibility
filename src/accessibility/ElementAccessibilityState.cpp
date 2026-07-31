#include "ElementAccessibilityState.h"

#include "AccessibleElement.h"
#include "AccessibilityBridge.h"
#include "Detail/ContextAccessibilityState.h"

#include <RmlUi/Core/Element.h>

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

} // namespace Rml
