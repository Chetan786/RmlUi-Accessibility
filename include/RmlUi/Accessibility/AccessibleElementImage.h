#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"

// ElementImage is currently an internal RmlUi header rather than an installed
// public header. Source builds include it through the pinned RmlUi source tree;
// this header is excluded from installation until ElementImage is public.
#include <Core/Elements/ElementImage.h>

namespace Rml {

class AccessibleElementImage : public ElementImage, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementImage, ElementImage)

	explicit AccessibleElementImage(const String& element_tag);
	~AccessibleElementImage() override;

private:
	Element& GetOwnerElement() override { return *this; }
	const Element& GetOwnerElement() const override { return *this; }
	ElementAccessibilityState& GetAccessibilityState() override { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const override { return accessibility_state; }

protected:
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnStyleSheetChange() override;
	void OnDpRatioChange() override;
	void OnChildAdd(Element* child) override;

private:
	ElementAccessibilityState accessibility_state{*this};
};

} // namespace Rml
