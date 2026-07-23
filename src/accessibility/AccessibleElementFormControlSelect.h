#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Elements/ElementFormControlSelect.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

class AccessibleElementFormControlSelect : public ElementFormControlSelect {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFormControlSelect, ElementFormControlSelect)

	explicit AccessibleElementFormControlSelect(const String& element_tag);
	~AccessibleElementFormControlSelect() override;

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
	void UpdateAccessibilityState();

	AccessibleElementSupport accessibility_state;
	String observed_value;
	int observed_selection = -1;
	bool observed_expanded = false;
	bool state_initialised = false;
};

} // namespace Rml
