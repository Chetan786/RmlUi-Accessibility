#pragma once

#include "AccessibleElement.h"

namespace Rml {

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

} // namespace Rml
