#pragma once

#include "AccessibleElementSupport.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/PropertyIdSet.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <type_traits>

namespace Rml {

/// Adapts an existing RmlUi element implementation to the accessibility
/// plugin without introducing an Element diamond or requiring language RTTI.
///
/// Applications may derive from a specialization of this class when they need
/// the native behavior of a custom RmlUi element base. The adapter owns the
/// element's accessibility state and forwards the common RmlUi mutation hooks
/// into it.
template <typename ElementType>
class AccessibleElementAdapter : public ElementType, public AccessibleElementSupport {
	static_assert(std::is_base_of_v<Element, ElementType>);

public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementAdapter<ElementType>, ElementType)

	explicit AccessibleElementAdapter(const String& element_tag) : ElementType(element_tag) {}
	~AccessibleElementAdapter() override = default;

protected:
	void OnResize() override
	{
		ElementType::OnResize();
		AccessibleElementSupport::OnResize();
	}

	void OnLayout() override
	{
		ElementType::OnLayout();
		AccessibleElementSupport::OnLayout();
	}

	void OnAttributeChange(const ElementAttributes& changed_attributes) override
	{
		ElementType::OnAttributeChange(changed_attributes);
		AccessibleElementSupport::OnAttributeChange();
	}

	void OnPropertyChange(const PropertyIdSet& changed_properties) override
	{
		ElementType::OnPropertyChange(changed_properties);
		AccessibleElementSupport::OnPropertyChange(changed_properties);
	}

	void OnPseudoClassChange(const String& pseudo_class, bool activate) override
	{
		ElementType::OnPseudoClassChange(pseudo_class, activate);
		AccessibleElementSupport::OnPseudoClassChange(pseudo_class);
	}

	void OnChildAdd(Element* child) override
	{
		ElementType::OnChildAdd(child);
		AccessibleElementSupport::OnChildAdd(child);
	}

	void OnChildRemove(Element* child) override
	{
		ElementType::OnChildRemove(child);
		AccessibleElementSupport::OnChildRemove(child);
	}

	ElementAccessibilityState accessibility_state{*this};

private:
	Element& GetOwnerElement() override { return *this; }
	const Element& GetOwnerElement() const override { return *this; }
	ElementAccessibilityState& GetAccessibilityState() override { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const override { return accessibility_state; }
};

} // namespace Rml
