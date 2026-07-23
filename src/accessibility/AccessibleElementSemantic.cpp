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

} // namespace Rml
