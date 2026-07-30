#pragma once

#include "ElementAccessibilityState.h"

#include <RmlUi/Core/Types.h>

namespace Rml {

class Element;
class AccessibleElementDocument;
class PropertyIdSet;

AccessibilityDirtyFlag GetAccessibilityPropertyDirtyFlags(const PropertyIdSet& changed_properties);

/// Shared state access and invalidation policy for accessible RmlUi elements.
///
/// The mixin deliberately does not derive from Element: each concrete class
/// must continue to derive from the corresponding RmlUi element implementation.
/// Implementors own their ElementAccessibilityState and expose it through the
/// private virtual accessors; the support object stores no duplicate pointer.
class AccessibleElementSupport {
public:
	virtual ~AccessibleElementSupport() = default;

	/// Return the accessible owner document, or nullptr before binding or when
	/// the element belongs to a document not managed by the bridge.
	AccessibleElementDocument* GetAccessibleDocument() const;
	/// Set the role used when no role attribute overrides this element.
	void SetDefaultRole(String role) { GetAccessibilityState().SetDefaultRole(std::move(role)); }
	/// Set the author-facing `role` attribute.
	void SetAccessibilityRole(String role);
	/// Return the effective role after native defaults and attribute overrides.
	String GetAccessibilityRole() const;
	/// Set author-facing ARIA attributes. These convenience methods are
	/// equivalent to calling Element::SetAttribute and remain visible through
	/// the ordinary RmlUi attribute API.
	void SetAccessibleLabel(String label);
	String GetAccessibleLabel() const;
	/// Return the computed accessible name, including relations and native text.
	String GetAccessibleName() const;
	void SetAccessibleDescription(String description);
	/// Return the computed accessible description, including relations.
	String GetAccessibleDescription() const;
	/// Return normalized descendant text used by accessible name computation.
	String GetAccessibleText(bool include_hidden = false) const;
	void SetAccessibilityHidden(bool hidden);
	bool IsAccessibilityHidden() const;
	void SetAccessibilityDisabled(bool disabled);
	bool IsAccessibilityDisabled() const;
	void SetAccessibilityRequired(bool required);
	bool IsAccessibilityRequired() const;
	void SetAccessibilityReadOnly(bool read_only);
	bool IsAccessibilityReadOnly() const;
	void SetAccessibilitySelected(bool selected);
	bool IsAccessibilitySelected() const;
	void SetAccessibilityExpanded(bool expanded);
	bool IsAccessibilityExpanded() const;
	void SetAccessibilityChecked(bool checked);
	bool IsAccessibilityChecked() const;
	void SetAccessibilityLabelledBy(String element_ids);
	String GetAccessibilityLabelledBy() const;
	void SetAccessibilityDescribedBy(String element_ids);
	String GetAccessibilityDescribedBy() const;
	void SetAccessibilityControls(String element_ids);
	String GetAccessibilityControls() const;
	void SetAccessibilityValue(double value);
	void SetAccessibilityValueRange(double minimum, double maximum);
	void SetAccessibilityValueText(String text);
	/// Return the application-wide AccessKit node ID, or zero before binding.
	AccessibilityNodeId GetNodeId() const { return GetAccessibilityState().GetNodeId(); }
	bool HasTextSelection() const { return GetAccessibilityState().HasTextSelection(); }
	int GetTextSelectionAnchor() const { return GetAccessibilityState().GetTextSelectionAnchor(); }
	int GetTextSelectionFocus() const { return GetAccessibilityState().GetTextSelectionFocus(); }
	void SetNativeTextSelection(int anchor, int focus) { GetAccessibilityState().SetNativeTextSelection(anchor, focus); }
	void MarkDirty(AccessibilityDirtyFlag flags) { GetAccessibilityState().MarkDirty(flags); }
	void InvalidateRadioGroupMembership() { GetAccessibilityState().InvalidateRadioGroupMembership(); }
	bool ReapplyTextSelectionOverride(int anchor, int focus) { return GetAccessibilityState().ReapplyTextSelectionOverride(anchor, focus); }

protected:
	// Concrete RmlUi overrides must call the matching helper after delegating to
	// their native base implementation so accessibility invalidation stays
	// consistent across all specialized element classes.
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
