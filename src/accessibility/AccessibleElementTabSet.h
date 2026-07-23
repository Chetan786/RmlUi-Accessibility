#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"

#include <RmlUi/Core/Elements/ElementTabSet.h>

namespace Rml {

class AccessibleElementTabSet : public ElementTabSet {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTabSet, ElementTabSet)

	explicit AccessibleElementTabSet(const String& element_tag);
	~AccessibleElementTabSet() override;

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state.GetAccessibilityState(); }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state.GetAccessibilityState(); }

protected:
	void OnUpdate() override;
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;

private:
	AccessibleElementSupport accessibility_state;
	int observed_active_tab = -1;
	int observed_tab_count = -1;
};

} // namespace Rml
