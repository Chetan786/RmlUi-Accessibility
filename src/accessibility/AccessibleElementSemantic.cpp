#include "AccessibleElementSemantic.h"

namespace Rml {

AccessibleElementForm::AccessibleElementForm(const String& element_tag) : ElementForm(element_tag), accessibility_state(*this)
{
	accessibility_state.SetDefaultRole("form");
}
void AccessibleElementForm::OnResize() { ElementForm::OnResize(); accessibility_state.OnResize(); }
void AccessibleElementForm::OnLayout() { ElementForm::OnLayout(); accessibility_state.OnLayout(); }
void AccessibleElementForm::OnAttributeChange(const ElementAttributes& attributes) { ElementForm::OnAttributeChange(attributes); accessibility_state.OnAttributeChange(); }
void AccessibleElementForm::OnPropertyChange(const PropertyIdSet& properties) { ElementForm::OnPropertyChange(properties); accessibility_state.OnPropertyChange(properties); }
void AccessibleElementForm::OnPseudoClassChange(const String& pseudo_class, bool activate) { ElementForm::OnPseudoClassChange(pseudo_class, activate); accessibility_state.OnPseudoClassChange(pseudo_class); }
void AccessibleElementForm::OnChildAdd(Element* child) { ElementForm::OnChildAdd(child); accessibility_state.OnChildAdd(child); }
void AccessibleElementForm::OnChildRemove(Element* child) { ElementForm::OnChildRemove(child); accessibility_state.OnChildRemove(child); }

AccessibleElementLink::AccessibleElementLink(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("link");
}

AccessibleElementList::AccessibleElementList(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("list");
}

AccessibleElementListItem::AccessibleElementListItem(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("list-item");
}

AccessibleElementSeparator::AccessibleElementSeparator(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("separator");
}

AccessibleElementFieldSet::AccessibleElementFieldSet(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("group");
}

AccessibleElementLegend::AccessibleElementLegend(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("legend");
}

AccessibleElementTable::AccessibleElementTable(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("table");
}

AccessibleElementTableCaption::AccessibleElementTableCaption(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("caption");
}

AccessibleElementTableRow::AccessibleElementTableRow(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("row");
}

AccessibleElementTableCell::AccessibleElementTableCell(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("cell");
}

AccessibleElementTableHeaderCell::AccessibleElementTableHeaderCell(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("column-header");
}

AccessibleElementTableRowGroup::AccessibleElementTableRowGroup(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("row-group");
}

#define RML_DEFINE_SEMANTIC_ELEMENT(ClassName, RoleName) \
	ClassName::ClassName(const String& element_tag) : AccessibleElement(element_tag) \
	{ accessibility_support.SetDefaultRole(RoleName); }

RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementMain, "main")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementNavigation, "navigation")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementSection, "section")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementArticle, "article")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementAside, "complementary")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementHeader, "header")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementFooter, "footer")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementFigure, "figure")
RML_DEFINE_SEMANTIC_ELEMENT(AccessibleElementFigureCaption, "figure-caption")

#undef RML_DEFINE_SEMANTIC_ELEMENT

#define RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT(ClassName, RoleName) \
	ClassName::ClassName(const String& element_tag) : AccessibleElement(element_tag) \
	{ accessibility_support.SetDefaultRole(RoleName); }
RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementMenu, "menu")
RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementMenuItem, "menu-item")
RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementDescriptionList, "description-list")
RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementDescriptionTerm, "list-item")
RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT(AccessibleElementDescriptionDetails, "list-item")
AccessibleElementDisclosure::AccessibleElementDisclosure(const String& element_tag) : AccessibleElement(element_tag)
{
	accessibility_support.SetDefaultRole("disclosure-triangle");
	// RmlUi does not have native <summary> behavior. Match the conventional
	// disclosure control by making it a sequential focus stop by default;
	// document CSS can still override this with tab-index: none.
	SetProperty(PropertyId::TabIndex, Property(Style::TabIndex::Auto));
}
#undef RML_DEFINE_SIMPLE_SEMANTIC_ELEMENT

} // namespace Rml
