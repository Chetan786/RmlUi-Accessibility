#pragma once

#include "ElementAccessibilityState.h"
#include "AccessibleElementSupport.h"
#include "DocumentAccessibilityState.h"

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

enum class AccessibilityPresentationMode { Application, Document };

class AccessibleElement : public Element, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElement, Element)

	explicit AccessibleElement(const String& element_tag);
	~AccessibleElement() override;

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
	void OnPseudoClassChange(const String& pseudo_class, bool activate) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;


	// Derived semantic elements use the support object to set their default role.
	protected:
	ElementAccessibilityState accessibility_state{*this};
};

class AccessibleElementDocument : public ElementDocument, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementDocument, ElementDocument)

	explicit AccessibleElementDocument(const String& element_tag);
	~AccessibleElementDocument() override;

	[[nodiscard]] AccessibilityPresentationMode GetPresentationMode() const;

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
	void OnPseudoClassChange(const String& pseudo_class, bool activate) override;
	void OnChildAdd(Element* child) override;
	void OnChildRemove(Element* child) override;

private:
	friend class AccessibilityBridge;

	void RebuildAccessibilityRelations();
	void ClearAccessibilityRelations();
	void CollectChangedTextElements(std::vector<Element*>& affected_elements);
	bool CollectChangedGeometry(std::vector<AccessibilityNodeId>& changed_node_ids);

	DocumentAccessibilityState& GetDocumentAccessibilityState() { return document_accessibility_state; }
	const DocumentAccessibilityState& GetDocumentAccessibilityState() const { return document_accessibility_state; }

	ElementAccessibilityState accessibility_state{*this};
	DocumentAccessibilityState document_accessibility_state;
};

} // namespace Rml
