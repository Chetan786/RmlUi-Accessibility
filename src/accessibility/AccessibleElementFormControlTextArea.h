#pragma once

#include "ElementAccessibilityState.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Elements/ElementFormControlTextArea.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

class AccessibleElementFormControlTextArea : public ElementFormControlTextArea {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFormControlTextArea, ElementFormControlTextArea)

	explicit AccessibleElementFormControlTextArea(const String& element_tag);
	~AccessibleElementFormControlTextArea() override;

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state; }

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
	ElementAccessibilityState accessibility_state;
	String observed_value;
	int observed_selection_start = 0;
	int observed_selection_end = 0;
	bool state_initialised = false;
};

} // namespace Rml
