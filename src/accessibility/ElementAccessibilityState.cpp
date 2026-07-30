#include "ElementAccessibilityState.h"

#include "AccessibleElement.h"
#include "AccessibilityBridge.h"

#include <RmlUi/Core/Element.h>

namespace Rml {

namespace {

const String state_query_event = "__rmlui_accessibility_state_query";
const String state_query_result = "result";

} // namespace

ElementAccessibilityState::ElementAccessibilityState(Element& owner_element) : element(owner_element)
{
	element.AddEventListener(state_query_event, this);
}

ElementAccessibilityState::~ElementAccessibilityState()
{
	if (bridge)
		bridge->UnbindElement(*this);
	if (registered_document)
		registered_document->UnregisterElementState(*this);
	element.RemoveEventListener(state_query_event, this);
}

void ElementAccessibilityState::MarkDirty(AccessibilityDirtyFlag flags)
{
	if (bridge)
		bridge->QueueDirtyElement(*this, flags);
}

void ElementAccessibilityState::InvalidateRadioGroupMembership()
{
	if (registered_document)
		registered_document->InvalidateRadioGroups();
}

void ElementAccessibilityState::OnChildAdd(Element* child)
{
	if (child == &element)
	{
		RegisterWithOwnerDocument();
		return;
	}
	if (!bridge || !child || !element.Contains(child))
		return;

	if (registered_document)
		registered_document->BindSubtree(*bridge, *child);
	MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Semantics);
}

void ElementAccessibilityState::RegisterWithOwnerDocument()
{
	auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(element.GetOwnerDocument());
	DocumentAccessibilityState* document_state =
		accessible_document ? &accessible_document->GetDocumentAccessibilityState() : nullptr;
	if (document_state == registered_document)
		return;
	if (registered_document)
		registered_document->UnregisterElementState(*this);
	if (document_state)
		document_state->RegisterElementState(*this);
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
	if (event.GetCurrentElement() != &element)
		return;
	auto** result = static_cast<ElementAccessibilityState**>(
		event.GetParameter<void*>(state_query_result, nullptr));
	if (result)
		*result = this;
}

void ElementAccessibilityState::OnChildRemove(Element* child)
{
	if (!bridge || !child || child == &element || !element.Contains(child))
		return;

	if (registered_document)
		registered_document->UnbindSubtree(*bridge, *child);
	MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Semantics);
}

} // namespace Rml
