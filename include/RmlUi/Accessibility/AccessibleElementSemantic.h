#pragma once

#include "AccessibleElement.h"

#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Elements/ElementForm.h>

namespace Rml {

/// Accessible semantic subclasses registered by
/// AccessibilityBridge::RegisterStandardElementSemantics().
///
/// RmlUi treats most of these tags as generic elements. Applications can
/// register these classes under standard or application-specific tag names,
/// and may derive from them to add widget behavior while retaining semantics.
class AccessibleElementForm : public ElementForm, public AccessibleElementSupport {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementForm, ElementForm)
	explicit AccessibleElementForm(const String& element_tag);
private:
	Element& GetOwnerElement() override { return *this; }
	const Element& GetOwnerElement() const override { return *this; }
	ElementAccessibilityState& GetAccessibilityState() override { return accessibility_state; }
	const ElementAccessibilityState& GetAccessibilityState() const override { return accessibility_state; }
protected:
	void OnResize() override;
	void OnLayout() override;
	void OnAttributeChange(const ElementAttributes&) override;
	void OnPropertyChange(const PropertyIdSet&) override;
	void OnPseudoClassChange(const String&, bool) override;
	void OnChildAdd(Element*) override;
	void OnChildRemove(Element*) override;
private:
	ElementAccessibilityState accessibility_state{*this};
};

class AccessibleElementLink : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementLink, AccessibleElement)
	explicit AccessibleElementLink(const String& element_tag);
};

class AccessibleElementList : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementList, AccessibleElement)
	explicit AccessibleElementList(const String& element_tag);
};

class AccessibleElementListItem : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementListItem, AccessibleElement)
	explicit AccessibleElementListItem(const String& element_tag);
};

class AccessibleElementSeparator : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementSeparator, AccessibleElement)
	explicit AccessibleElementSeparator(const String& element_tag);
};

class AccessibleElementFieldSet : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFieldSet, AccessibleElement)
	explicit AccessibleElementFieldSet(const String& element_tag);
};

class AccessibleElementLegend : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementLegend, AccessibleElement)
	explicit AccessibleElementLegend(const String& element_tag);
};

class AccessibleElementTable : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTable, AccessibleElement)
	explicit AccessibleElementTable(const String& element_tag);
};

class AccessibleElementTableCaption : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTableCaption, AccessibleElement)
	explicit AccessibleElementTableCaption(const String& element_tag);
};

class AccessibleElementTableRow : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTableRow, AccessibleElement)
	explicit AccessibleElementTableRow(const String& element_tag);
};

class AccessibleElementTableCell : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTableCell, AccessibleElement)
	explicit AccessibleElementTableCell(const String& element_tag);
};

class AccessibleElementTableHeaderCell : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTableHeaderCell, AccessibleElement)
	explicit AccessibleElementTableHeaderCell(const String& element_tag);
};

class AccessibleElementTableRowGroup : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementTableRowGroup, AccessibleElement)
	explicit AccessibleElementTableRowGroup(const String& element_tag);
};

class AccessibleElementMain : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementMain, AccessibleElement)
	explicit AccessibleElementMain(const String& element_tag);
};
class AccessibleElementNavigation : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementNavigation, AccessibleElement)
	explicit AccessibleElementNavigation(const String& element_tag);
};
class AccessibleElementSection : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementSection, AccessibleElement)
	explicit AccessibleElementSection(const String& element_tag);
};
class AccessibleElementArticle : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementArticle, AccessibleElement)
	explicit AccessibleElementArticle(const String& element_tag);
};
class AccessibleElementAside : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementAside, AccessibleElement)
	explicit AccessibleElementAside(const String& element_tag);
};
class AccessibleElementHeader : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementHeader, AccessibleElement)
	explicit AccessibleElementHeader(const String& element_tag);
};
class AccessibleElementFooter : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFooter, AccessibleElement)
	explicit AccessibleElementFooter(const String& element_tag);
};
class AccessibleElementFigure : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFigure, AccessibleElement)
	explicit AccessibleElementFigure(const String& element_tag);
};
class AccessibleElementFigureCaption : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementFigureCaption, AccessibleElement)
	explicit AccessibleElementFigureCaption(const String& element_tag);
};

#define RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT(ClassName) \
class ClassName : public AccessibleElement { \
public: RMLUI_RTTI_DefineWithParent(ClassName, AccessibleElement) \
	explicit ClassName(const String& element_tag); \
};
RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementMenu)
RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementMenuItem)
RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementDescriptionList)
RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementDescriptionTerm)
RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementDescriptionDetails)
#undef RML_DECLARE_SIMPLE_SEMANTIC_ELEMENT

class AccessibleElementDisclosure : public AccessibleElement, public EventListener {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementDisclosure, AccessibleElement)
	explicit AccessibleElementDisclosure(const String& element_tag);
	~AccessibleElementDisclosure() override;
	void ProcessEvent(Event& event) override;
};

} // namespace Rml
