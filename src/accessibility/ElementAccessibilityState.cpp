#include "ElementAccessibilityState.h"

#include "AccessibilityBridge.h"

#include <RmlUi/Core/Element.h>

namespace Rml {

ElementAccessibilityState::ElementAccessibilityState(Element& owner_element) : element(owner_element) {}

ElementAccessibilityState::~ElementAccessibilityState()
{
	if (bridge)
		bridge->UnbindElement(*this);
}

void ElementAccessibilityState::MarkDirty(AccessibilityDirtyFlag flags)
{
	if (bridge)
		bridge->QueueDirtyElement(*this, flags);
}

void ElementAccessibilityState::InvalidateRadioGroupMembership()
{
	if (bridge)
		bridge->InvalidateRadioGroups(element);
}

void ElementAccessibilityState::OnChildAdd(Element* child)
{
	if (!bridge || !child || child == &element || !element.Contains(child))
		return;

	bridge->BindSubtree(*child);
	MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Semantics);
}

void ElementAccessibilityState::OnChildRemove(Element* child)
{
	if (!bridge || !child || child == &element || !element.Contains(child))
		return;

	bridge->UnbindSubtree(*child);
	MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Semantics);
}

} // namespace Rml
