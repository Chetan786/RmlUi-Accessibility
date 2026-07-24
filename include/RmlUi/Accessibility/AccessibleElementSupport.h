#pragma once

#include "ElementAccessibilityState.h"

#include <RmlUi/Core/Types.h>

namespace Rml {

class Element;
class PropertyIdSet;

AccessibilityDirtyFlag GetAccessibilityPropertyDirtyFlags(const PropertyIdSet& changed_properties);

// Shared state and invalidation policy for accessible RmlUi elements. The
// support object deliberately does not derive from Element: concrete bridge
// classes must continue to derive from the corresponding RmlUi element type.
class AccessibleElementSupport {
public:
	explicit AccessibleElementSupport(Element& owner_element) : accessibility_state(owner_element) {}

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state; }
	void SetDefaultRole(String role) { accessibility_state.SetDefaultRole(std::move(role)); }
	AccessibilityNodeId GetNodeId() const { return accessibility_state.GetNodeId(); }
	bool HasTextSelection() const { return accessibility_state.HasTextSelection(); }
	int GetTextSelectionAnchor() const { return accessibility_state.GetTextSelectionAnchor(); }
	int GetTextSelectionFocus() const { return accessibility_state.GetTextSelectionFocus(); }
	void SetNativeTextSelection(int anchor, int focus) { accessibility_state.SetNativeTextSelection(anchor, focus); }
	void MarkDirty(AccessibilityDirtyFlag flags) { accessibility_state.MarkDirty(flags); }
	void InvalidateRadioGroupMembership() { accessibility_state.InvalidateRadioGroupMembership(); }
	bool ReapplyTextSelectionOverride(int anchor, int focus) { return accessibility_state.ReapplyTextSelectionOverride(anchor, focus); }

	void OnResize();
	void OnLayout();
	void OnAttributeChange();
	void OnPropertyChange(const PropertyIdSet& changed_properties);
	void OnPseudoClassChange(const String& pseudo_class);
	void OnChildAdd(Element* child);
	void OnChildRemove(Element* child);

private:
	ElementAccessibilityState accessibility_state;
};

} // namespace Rml
