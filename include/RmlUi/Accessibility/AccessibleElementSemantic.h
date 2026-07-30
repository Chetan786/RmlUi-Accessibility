#pragma once

#include "AccessibleElement.h"

#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Elements/ElementForm.h>

namespace Rml {

/// Accessible semantic element types registered by
/// AccessibilityBridge::RegisterStandardElementSemantics().
///
/// RmlUi treats most of these tags as generic elements. Applications can
/// register these classes under standard or application-specific tag names,
/// and may derive from them to add widget behavior while retaining semantics.
class AccessibleElementForm : public AccessibleElementAdapter<ElementForm> {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementForm, AccessibleElementAdapter<ElementForm>)
	explicit AccessibleElementForm(const String& element_tag);
};

namespace Detail {

enum class SemanticElementKind {
	Link,
	List,
	ListItem,
	Separator,
	FieldSet,
	Legend,
	Table,
	TableCaption,
	TableRow,
	TableCell,
	TableHeaderCell,
	TableRowGroup,
	Main,
	Navigation,
	Section,
	Article,
	Aside,
	Header,
	Footer,
	Figure,
	FigureCaption,
	Menu,
	MenuItem,
	DescriptionList,
	DescriptionTerm,
	DescriptionDetails,
};

constexpr const char* GetSemanticElementRole(SemanticElementKind kind)
{
	switch (kind)
	{
	case SemanticElementKind::Link: return "link";
	case SemanticElementKind::List: return "list";
	case SemanticElementKind::ListItem: return "list-item";
	case SemanticElementKind::Separator: return "separator";
	case SemanticElementKind::FieldSet: return "group";
	case SemanticElementKind::Legend: return "legend";
	case SemanticElementKind::Table: return "table";
	case SemanticElementKind::TableCaption: return "caption";
	case SemanticElementKind::TableRow: return "row";
	case SemanticElementKind::TableCell: return "cell";
	case SemanticElementKind::TableHeaderCell: return "column-header";
	case SemanticElementKind::TableRowGroup: return "row-group";
	case SemanticElementKind::Main: return "main";
	case SemanticElementKind::Navigation: return "navigation";
	case SemanticElementKind::Section: return "section";
	case SemanticElementKind::Article: return "article";
	case SemanticElementKind::Aside: return "complementary";
	case SemanticElementKind::Header: return "header";
	case SemanticElementKind::Footer: return "footer";
	case SemanticElementKind::Figure: return "figure";
	case SemanticElementKind::FigureCaption: return "figure-caption";
	case SemanticElementKind::Menu: return "menu";
	case SemanticElementKind::MenuItem: return "menu-item";
	case SemanticElementKind::DescriptionList: return "description-list";
	case SemanticElementKind::DescriptionTerm:
	case SemanticElementKind::DescriptionDetails: return "list-item";
	}
	return "";
}

template <SemanticElementKind Kind>
class AccessibleSemanticElement : public AccessibleElement {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleSemanticElement<Kind>, AccessibleElement)

	explicit AccessibleSemanticElement(const String& element_tag) : AccessibleElement(element_tag)
	{
		SetDefaultRole(GetSemanticElementRole(Kind));
	}
};

} // namespace Detail

using AccessibleElementLink = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Link>;
using AccessibleElementList = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::List>;
using AccessibleElementListItem = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::ListItem>;
using AccessibleElementSeparator = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Separator>;
using AccessibleElementFieldSet = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::FieldSet>;
using AccessibleElementLegend = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Legend>;
using AccessibleElementTable = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Table>;
using AccessibleElementTableCaption = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::TableCaption>;
using AccessibleElementTableRow = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::TableRow>;
using AccessibleElementTableCell = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::TableCell>;
using AccessibleElementTableHeaderCell = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::TableHeaderCell>;
using AccessibleElementTableRowGroup = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::TableRowGroup>;
using AccessibleElementMain = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Main>;
using AccessibleElementNavigation = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Navigation>;
using AccessibleElementSection = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Section>;
using AccessibleElementArticle = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Article>;
using AccessibleElementAside = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Aside>;
using AccessibleElementHeader = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Header>;
using AccessibleElementFooter = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Footer>;
using AccessibleElementFigure = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Figure>;
using AccessibleElementFigureCaption = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::FigureCaption>;
using AccessibleElementMenu = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::Menu>;
using AccessibleElementMenuItem = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::MenuItem>;
using AccessibleElementDescriptionList = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::DescriptionList>;
using AccessibleElementDescriptionTerm = Detail::AccessibleSemanticElement<Detail::SemanticElementKind::DescriptionTerm>;
using AccessibleElementDescriptionDetails =
	Detail::AccessibleSemanticElement<Detail::SemanticElementKind::DescriptionDetails>;

class AccessibleElementDisclosure : public AccessibleElement, public EventListener {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementDisclosure, AccessibleElement)
	explicit AccessibleElementDisclosure(const String& element_tag);
	~AccessibleElementDisclosure() override;
	void ProcessEvent(Event& event) override;
};

} // namespace Rml
