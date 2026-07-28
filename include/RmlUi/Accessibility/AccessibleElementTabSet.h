#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"

#include <RmlUi/Core/Elements/ElementTabSet.h>

namespace Rml {

class AccessibleElementTabSet : public ElementTabSet, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTabSet, ElementTabSet)

	explicit AccessibleElementTabSet(const String& element_tag);
	~AccessibleElementTabSet() override;

private:
	Element& GetOwnerElement() override { return *this; }
	const Element& GetOwnerElement() const override { return *this; }
	ElementAccessibilityState& GetAccessibilityState() override { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const override { return accessibility_state; }

protected:
	void OnUpdate() override;
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;

private:
	ElementAccessibilityState accessibility_state{*this};
	int observed_active_tab = -1;
	int observed_tab_count = -1;
};

} // namespace Rml
