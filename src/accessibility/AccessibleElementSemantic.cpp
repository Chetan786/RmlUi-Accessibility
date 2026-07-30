#include "AccessibleElementSemantic.h"

#include <RmlUi/Core/Input.h>

namespace Rml {

AccessibleElementForm::AccessibleElementForm(const String& element_tag) : AccessibleElementAdapter(element_tag)
{
	SetDefaultRole("form");
}

AccessibleElementDisclosure::AccessibleElementDisclosure(const String& element_tag) : AccessibleElement(element_tag)
{
	SetDefaultRole("disclosure-triangle");
	// RmlUi does not have native <summary> behavior. Match the conventional
	// disclosure control by making it a sequential focus stop by default;
	// document CSS can still override this with tab-index: none.
	SetProperty(PropertyId::TabIndex, Property(Style::TabIndex::Auto));
	AddEventListener(EventId::Click, this, false);
	AddEventListener(EventId::Keydown, this, false);
}

AccessibleElementDisclosure::~AccessibleElementDisclosure()
{
	RemoveEventListener(EventId::Click, this, false);
	RemoveEventListener(EventId::Keydown, this, false);
}

void AccessibleElementDisclosure::ProcessEvent(Event& event)
{
	if (event.GetPhase() != EventPhase::Target)
		return;

	const bool activate = event == EventId::Click ||
		(event == EventId::Keydown &&
			(event.GetParameter<int>("key_identifier", 0) == Input::KI_RETURN ||
			 event.GetParameter<int>("key_identifier", 0) == Input::KI_SPACE));
	if (!activate)
		return;

	if (Element* details = GetParentNode())
	{
		if (details->HasAttribute("open"))
			details->RemoveAttribute("open");
		else
			details->SetAttribute("open", true);
		event.StopPropagation();
	}
}

} // namespace Rml
