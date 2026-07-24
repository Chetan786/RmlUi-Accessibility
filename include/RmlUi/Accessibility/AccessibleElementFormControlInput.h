#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Elements/ElementFormControlInput.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

class AccessibleElementFormControlInput : public ElementFormControlInput {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFormControlInput, ElementFormControlInput)

	explicit AccessibleElementFormControlInput(const String& element_tag);
	~AccessibleElementFormControlInput() override;

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state.GetAccessibilityState(); }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state.GetAccessibilityState(); }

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
	AccessibleElementSupport accessibility_state;
	String observed_range_value;
	int observed_selection_start = 0;
	int observed_selection_end = 0;
	bool selection_initialised = false;
	bool range_value_initialised = false;
};

} // namespace Rml
