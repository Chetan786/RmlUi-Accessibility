#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Elements/ElementFormControlTextArea.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

class AccessibleElementFormControlTextArea : public ElementFormControlTextArea, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFormControlTextArea, ElementFormControlTextArea)

	explicit AccessibleElementFormControlTextArea(const String& element_tag);
	~AccessibleElementFormControlTextArea() override;

private:
	Element& GetOwnerElement() override { return *this; }
	const Element& GetOwnerElement() const override { return *this; }
	ElementAccessibilityState& GetAccessibilityState() override { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const override { return accessibility_state; }

public:
	// RmlUi's widget currently loses vertical cursor movement for some short,
	// explicit-newline layouts. Keep the accessibility-facing caret usable by
	// applying the same line/column movement to the textarea's canonical value.
	bool HandleVerticalNavigation(int direction, bool extend_selection);
	bool HandleLineBoundaryNavigation(bool to_end, bool extend_selection, bool whole_document);

protected:
	void OnUpdate() override;
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnPseudoClassChange(const String& pseudo_class, bool activate) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;

private:
	ElementAccessibilityState accessibility_state{*this};
	String observed_value;
	int observed_selection_start = 0;
	int observed_selection_end = 0;
	bool state_initialised = false;
};

} // namespace Rml
