#pragma once

#include "ElementAccessibilityState.h"

#include <RmlUi/Core/Types.h>

namespace Rml {

class Element;
class ElementDocument;
class AccessibleElementDocument;
class PropertyIdSet;

AccessibilityDirtyFlag GetAccessibilityPropertyDirtyFlags(const PropertyIdSet& changed_properties);

// Shared state and invalidation policy for accessible RmlUi elements. The
// support object deliberately does not derive from Element: concrete bridge
// classes must continue to derive from the corresponding RmlUi element type.
class AccessibleElementSupport {
public:
	virtual ~AccessibleElementSupport() = default;

	ElementDocument* GetOwnerDocument() const;
	AccessibleElementDocument* GetAccessibleDocument() const;
	void SetDefaultRole(String role) { GetAccessibilityState().SetDefaultRole(std::move(role)); }
	AccessibilityNodeId GetNodeId() const { return GetAccessibilityState().GetNodeId(); }
	bool HasTextSelection() const { return GetAccessibilityState().HasTextSelection(); }
	int GetTextSelectionAnchor() const { return GetAccessibilityState().GetTextSelectionAnchor(); }
	int GetTextSelectionFocus() const { return GetAccessibilityState().GetTextSelectionFocus(); }
	void SetNativeTextSelection(int anchor, int focus) { GetAccessibilityState().SetNativeTextSelection(anchor, focus); }
	void MarkDirty(AccessibilityDirtyFlag flags) { GetAccessibilityState().MarkDirty(flags); }
	void InvalidateRadioGroupMembership() { GetAccessibilityState().InvalidateRadioGroupMembership(); }
	bool ReapplyTextSelectionOverride(int anchor, int focus) { return GetAccessibilityState().ReapplyTextSelectionOverride(anchor, focus); }

protected:
	void OnResize();
	void OnLayout();
	void OnAttributeChange();
	void OnPropertyChange(const PropertyIdSet& changed_properties);
	void OnPseudoClassChange(const String& pseudo_class);
	void OnChildAdd(Element* child);
	void OnChildRemove(Element* child);

private:
	friend class AccessibilityBridge;

	virtual Element& GetOwnerElement() = 0;
	virtual const Element& GetOwnerElement() const = 0;
	virtual ElementAccessibilityState& GetAccessibilityState() = 0;
	virtual const ElementAccessibilityState& GetAccessibilityState() const = 0;
};

} // namespace Rml
