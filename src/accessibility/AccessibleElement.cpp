#include "AccessibleElement.h"

#include "AccessibleElementFormControlInput.h"
#include "AccessibleElementFormControlSelect.h"
#include "AccessibleElementFormControlTextArea.h"
#include "AccessibleElementImage.h"
#include "AccessibleElementProgress.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/PropertyIdSet.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

namespace {

constexpr AccessibilityDirtyFlag geometry_and_semantics =
	AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Semantics;

AccessibilityDirtyFlag GetPropertyDirtyFlags(const PropertyIdSet& changed_properties)
{
	AccessibilityDirtyFlag result = geometry_and_semantics;
	if (changed_properties.Contains(PropertyId::Display) || changed_properties.Contains(PropertyId::Visibility))
		result |= AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree;
	return result;
}

} // namespace

AccessibleElement::AccessibleElement(const String& element_tag) : Element(element_tag), accessibility_state(*this) {}

AccessibleElement::~AccessibleElement() = default;

void AccessibleElement::OnResize()
{
	Element::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElement::OnLayout()
{
	Element::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElement::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	Element::OnAttributeChange(changed_attributes);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElement::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	Element::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(GetPropertyDirtyFlags(changed_properties));
}

void AccessibleElement::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	Element::OnPseudoClassChange(pseudo_class, activate);

	if (pseudo_class == "focus" || pseudo_class == "checked" || pseudo_class == "selected" || pseudo_class == "disabled")
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void AccessibleElement::OnChildAdd(Element* child)
{
	Element::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

void AccessibleElement::OnChildRemove(Element* child)
{
	Element::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
}

AccessibleElementDocument::AccessibleElementDocument(const String& element_tag) : ElementDocument(element_tag), accessibility_state(*this) {}

AccessibleElementDocument::~AccessibleElementDocument() = default;

void AccessibleElementDocument::OnResize()
{
	ElementDocument::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementDocument::OnLayout()
{
	ElementDocument::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementDocument::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementDocument::OnAttributeChange(changed_attributes);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementDocument::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementDocument::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(GetPropertyDirtyFlags(changed_properties));
}

void AccessibleElementDocument::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	ElementDocument::OnPseudoClassChange(pseudo_class, activate);

	if (pseudo_class == "focus" || pseudo_class == "checked" || pseudo_class == "selected" || pseudo_class == "disabled")
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void AccessibleElementDocument::OnChildAdd(Element* child)
{
	ElementDocument::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

void AccessibleElementDocument::OnChildRemove(Element* child)
{
	ElementDocument::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
}

ElementAccessibilityState* GetElementAccessibilityState(Element* element)
{
	if (!element)
		return nullptr;

	if (auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(element))
		return &accessible_document->GetAccessibilityState();
	if (auto* accessible_input = rmlui_dynamic_cast<AccessibleElementFormControlInput*>(element))
		return &accessible_input->GetAccessibilityState();
	if (auto* accessible_select = rmlui_dynamic_cast<AccessibleElementFormControlSelect*>(element))
		return &accessible_select->GetAccessibilityState();
	if (auto* accessible_text_area = rmlui_dynamic_cast<AccessibleElementFormControlTextArea*>(element))
		return &accessible_text_area->GetAccessibilityState();
	if (auto* accessible_image = rmlui_dynamic_cast<AccessibleElementImage*>(element))
		return &accessible_image->GetAccessibilityState();
	if (auto* accessible_progress = rmlui_dynamic_cast<AccessibleElementProgress*>(element))
		return &accessible_progress->GetAccessibilityState();
	if (auto* accessible_element = rmlui_dynamic_cast<AccessibleElement*>(element))
		return &accessible_element->GetAccessibilityState();

	return nullptr;
}

const ElementAccessibilityState* GetElementAccessibilityState(const Element* element)
{
	return GetElementAccessibilityState(const_cast<Element*>(element));
}

} // namespace Rml
