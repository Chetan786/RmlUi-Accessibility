#pragma once

#include "ElementAccessibilityState.h"

// ElementImage is currently an internal RmlUi header rather than an installed
// public header. The prototype includes it through RmlUi's source tree.
#include <Core/Elements/ElementImage.h>

namespace Rml {

class AccessibleElementImage : public ElementImage {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementImage, ElementImage)

	explicit AccessibleElementImage(const String& element_tag);
	~AccessibleElementImage() override;

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state; }

protected:
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnStyleSheetChange() override;
	void OnDpRatioChange() override;
	void OnChildAdd(Element* child) override;

private:
	ElementAccessibilityState accessibility_state;
};

} // namespace Rml
