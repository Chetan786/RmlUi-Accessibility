#include "AccessibleElementImage.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/PropertyIdSet.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

AccessibleElementImage::AccessibleElementImage(const String& element_tag) :
	ElementImage(element_tag), accessibility_state(*this)
{}

AccessibleElementImage::~AccessibleElementImage() = default;

void AccessibleElementImage::OnResize()
{
	ElementImage::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementImage::OnLayout()
{
	ElementImage::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementImage::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementImage::OnAttributeChange(changed_attributes);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementImage::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementImage::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementImage::OnStyleSheetChange()
{
	ElementImage::OnStyleSheetChange();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementImage::OnDpRatioChange()
{
	ElementImage::OnDpRatioChange();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementImage::OnChildAdd(Element* child)
{
	ElementImage::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

} // namespace Rml
