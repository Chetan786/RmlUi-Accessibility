#include "AccessibleElementTabSet.h"

#include <RmlUi/Core/PropertyIdSet.h>

namespace Rml {

AccessibleElementTabSet::AccessibleElementTabSet(const String& element_tag) :
	ElementTabSet(element_tag), accessibility_state(*this)
{}

AccessibleElementTabSet::~AccessibleElementTabSet() = default;

void AccessibleElementTabSet::OnUpdate()
{
	ElementTabSet::OnUpdate();
	const int current_active_tab = GetActiveTab();
	const int tab_count = GetNumTabs();
	if (current_active_tab != observed_active_tab || tab_count != observed_tab_count)
	{
		observed_active_tab = current_active_tab;
		observed_tab_count = tab_count;
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Children |
			AccessibilityDirtyFlag::Subtree);
	}
}

void AccessibleElementTabSet::OnResize()
{
	ElementTabSet::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementTabSet::OnLayout()
{
	ElementTabSet::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementTabSet::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementTabSet::OnAttributeChange(changed_attributes);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementTabSet::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementTabSet::OnPropertyChange(changed_properties);
	AccessibilityDirtyFlag flags = AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Semantics;
	if (changed_properties.Contains(PropertyId::Display) || changed_properties.Contains(PropertyId::Visibility))
		flags |= AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree;
	accessibility_state.MarkDirty(flags);
}

void AccessibleElementTabSet::OnChildAdd(Element* child)
{
	ElementTabSet::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementTabSet::OnChildRemove(Element* child)
{
	ElementTabSet::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree);
}

} // namespace Rml
