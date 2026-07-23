#include "AccessibleElementSemantic.h"

namespace Rml {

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

} // namespace Rml
