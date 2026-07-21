#pragma once

#include "ElementAccessibilityState.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

class AccessibleElement : public Element {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElement, Element)

	explicit AccessibleElement(const String& element_tag);
	~AccessibleElement() override;

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state; }

protected:
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnPseudoClassChange(const String& pseudo_class, bool activate) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;

private:
	ElementAccessibilityState accessibility_state;
};

class AccessibleElementDocument : public ElementDocument {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementDocument, ElementDocument)

	explicit AccessibleElementDocument(const String& element_tag);
	~AccessibleElementDocument() override;

	ElementAccessibilityState& GetAccessibilityState() { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const { return accessibility_state; }

protected:
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
	void OnPropertyChange(const PropertyIdSet& changed_properties) override;
	void OnPseudoClassChange(const String& pseudo_class, bool activate) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;

private:
	ElementAccessibilityState accessibility_state;
};

} // namespace Rml
