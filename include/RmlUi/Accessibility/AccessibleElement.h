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

/// Selects whether a document behaves as an application surface or exposes a
/// synthesized read-only text stream for screen-reader document navigation.
enum class AccessibilityPresentationMode { Application, Document };

/// Accessible implementation of RmlUi's generic Element.
/// Derive application-specific semantic elements from this class when they do
/// not require the behavior of a more specialized RmlUi element type.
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

	// Derived semantic elements set their compile-time role through the support object.
	ElementAccessibilityState accessibility_state{*this};
};

/// Accessible document root installed for the `body` tag by AccessibilityBridge.
/// Custom document instancers must derive from this class to participate in
/// automatic lifecycle tracking and document-local reconciliation.
class AccessibleElementDocument : public ElementDocument, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementDocument, ElementDocument)

	explicit AccessibleElementDocument(const String& element_tag);
	~AccessibleElementDocument() override;

	/// Return the mode selected by the document's `data-a11y-presentation`
	/// attribute. Application mode is used for missing or unrecognized values.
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
