#include "AccessibilityBridge.h"
#include "AccessibleElementFormControlInput.h"
#include "AccessibleElementFormControlSelect.h"
#include "AccessibleElementFormControlTextArea.h"
#include "AccessibleElementImage.h"
#include "AccessibleElementProgress.h"
#include "AccessibleElementSemantic.h"
#include "AccessibleElementTabSet.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Log.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <utility>

namespace Rml {

AccessibilityBridge::AccessibilityBridge(AccessibilityWakeCallback new_wake_callback) :
	wake_callback(std::move(new_wake_callback))
{
	RegisterElement<AccessibleElement>("*");
	RegisterElement<AccessibleElementDocument>("body");
	RegisterElement<AccessibleElementFormControlInput>("input");
	RegisterElement<AccessibleElementFormControlSelect>("select");
	RegisterElement<AccessibleElementFormControlTextArea>("textarea");
	RegisterElement<AccessibleElementImage>("img");
	RegisterElement<AccessibleElementProgress>("progress");
	RegisterElement<AccessibleElementProgress>("progressbar");
	RegisterElement<AccessibleElementTabSet>("tabset");
	RegisterPlugin(this);
}

AccessibilityBridge::~AccessibilityBridge()
{
	UnregisterPlugin(this);
	RestoreRegisteredElementInstancers();
	DetachAllContexts();
}

void AccessibilityBridge::RegisterElementInstancer(const String& tag, ElementInstancer& instancer)
{
	const String normalized_tag = StringUtilities::ToLower(tag);
	const auto existing = std::find_if(element_instancer_registrations.begin(), element_instancer_registrations.end(),
		[&normalized_tag](const RegisteredElementInstancer& registration) { return registration.tag == normalized_tag; });
	if (existing == element_instancer_registrations.end())
		element_instancer_registrations.push_back({normalized_tag, Factory::GetElementInstancer(normalized_tag)});
	Factory::RegisterElementInstancer(tag, &instancer);
}

void AccessibilityBridge::RestoreRegisteredElementInstancers()
{
	if (element_instancers_restored)
		return;
	for (auto iterator = element_instancer_registrations.rbegin(); iterator != element_instancer_registrations.rend(); ++iterator)
		Factory::RegisterElementInstancer(iterator->tag, iterator->previous);
	element_instancers_restored = true;
}

void AccessibilityBridge::RegisterStandardElementSemantics()
{
	RegisterElement<AccessibleElementLink>("a");
	RegisterElement<AccessibleElementList>("ul");
	RegisterElement<AccessibleElementList>("ol");
	RegisterElement<AccessibleElementListItem>("li");
	RegisterElement<AccessibleElementSeparator>("hr");
	RegisterElement<AccessibleElementFieldSet>("fieldset");
	RegisterElement<AccessibleElementLegend>("legend");
	RegisterElement<AccessibleElementTable>("table");
	RegisterElement<AccessibleElementTableCaption>("caption");
	RegisterElement<AccessibleElementTableRow>("tr");
	RegisterElement<AccessibleElementTableCell>("td");
	RegisterElement<AccessibleElementTableHeaderCell>("th");
	RegisterElement<AccessibleElementTableRowGroup>("thead");
	RegisterElement<AccessibleElementTableRowGroup>("tbody");
	RegisterElement<AccessibleElementTableRowGroup>("tfoot");
	RegisterElement<AccessibleElementMain>("main");
	RegisterElement<AccessibleElementNavigation>("nav");
	RegisterElement<AccessibleElementSection>("section");
	RegisterElement<AccessibleElementArticle>("article");
	RegisterElement<AccessibleElementAside>("aside");
	RegisterElement<AccessibleElementHeader>("header");
	RegisterElement<AccessibleElementFooter>("footer");
	RegisterElement<AccessibleElementFigure>("figure");
	RegisterElement<AccessibleElementFigureCaption>("figcaption");
	RegisterElement<AccessibleElementForm>("form");
	RegisterElement<AccessibleElementMenu>("menu");
	RegisterElement<AccessibleElementMenuItem>("menuitem");
	RegisterElement<AccessibleElementDescriptionList>("dl");
	RegisterElement<AccessibleElementDescriptionTerm>("dt");
	RegisterElement<AccessibleElementDescriptionDetails>("dd");
}

Detail::ContextAccessibilityState* AccessibilityBridge::GetContextState(Context& context)
{
	const auto iterator = context_states.find(&context);
	return iterator != context_states.end() ? &iterator->second : nullptr;
}

const Detail::ContextAccessibilityState* AccessibilityBridge::GetContextState(const Context& context) const
{
	const auto iterator = context_states.find(const_cast<Context*>(&context));
	return iterator != context_states.end() ? &iterator->second : nullptr;
}

AccessibilityContext* AccessibilityBridge::GetAccessibilityContext(Context& context)
{
	Detail::ContextAccessibilityState* context_state = GetContextState(context);
	return context_state ? &context_state->public_interface : nullptr;
}

const AccessibilityContext* AccessibilityBridge::GetAccessibilityContext(const Context& context) const
{
	const Detail::ContextAccessibilityState* context_state = GetContextState(context);
	return context_state ? &context_state->public_interface : nullptr;
}

bool AccessibilityBridge::IsActive() const
{
	return std::any_of(context_states.begin(), context_states.end(),
		[](const auto& item) { return item.second.accesskit_active.load(); });
}

void AccessibilityBridge::OnContextCreate(Context* context)
{
	if (!context)
		return;
	auto [iterator, inserted] = context_states.try_emplace(context, *this, *context, next_node_id++);
	if (inserted)
		iterator->second.InitialiseAccessKit();
}

void AccessibilityBridge::OnContextDestroy(Context* context)
{
	if (!context)
		return;
	const auto iterator = context_states.find(context);
	if (iterator == context_states.end())
		return;

	Detail::ContextAccessibilityState& context_state = iterator->second;
	while (!context_state.documents.empty())
	{
		auto* document = rmlui_dynamic_cast<ElementDocument*>(context_state.documents.back().get());
		if (!document)
		{
			context_state.documents.pop_back();
			continue;
		}
		context_state.RemoveDocument(*document);
	}
	while (context_state.dirty_head)
		context_state.RemoveDirtyElement(*context_state.dirty_head);
	context_states.erase(iterator);
}

void AccessibilityBridge::OnDocumentLoad(ElementDocument* loaded_document)
{
	if (loaded_document)
	{
		if (Context* context = loaded_document->GetContext())
		{
			if (Detail::ContextAccessibilityState* context_state = GetContextState(*context))
				context_state->AddDocument(*loaded_document);
		}
	}
}

void AccessibilityBridge::OnDocumentUnload(ElementDocument* unloaded_document)
{
	if (unloaded_document)
	{
		if (Context* context = unloaded_document->GetContext())
		{
			if (Detail::ContextAccessibilityState* context_state = GetContextState(*context))
				context_state->RemoveDocument(*unloaded_document);
		}
	}
}

int AccessibilityBridge::GetEventClasses()
{
	return Plugin::EVT_BASIC | Plugin::EVT_DOCUMENT | Plugin::EVT_ELEMENT;
}

void AccessibilityBridge::OnElementDestroy(Element* destroyed_element)
{
	if (destroyed_element)
	{
		ElementDocument* owner_document = destroyed_element->GetOwnerDocument();
		if (auto* accessible_document = rmlui_dynamic_cast<AccessibleElementDocument*>(owner_document))
			accessible_document->GetDocumentAccessibilityState().RemoveRelationSource(destroyed_element, true);
	}
}

void AccessibilityBridge::OnShutdown()
{
	RestoreRegisteredElementInstancers();
	DetachAllContexts();
}

void AccessibilityBridge::DetachAllContexts()
{
	for (auto& [context, context_state] : context_states)
	{
		(void)context;
		while (!context_state.documents.empty())
		{
			auto* document = rmlui_dynamic_cast<ElementDocument*>(context_state.documents.back().get());
			if (!document)
				context_state.documents.pop_back();
			else
				context_state.RemoveDocument(*document);
		}
	}
	context_states.clear();
}


} // namespace Rml
