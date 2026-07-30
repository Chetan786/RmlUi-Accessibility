#include "AccessibleElement.h"
#include "AccessibilityBridge.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/ElementText.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <limits>

namespace Rml {

AccessibleElement::AccessibleElement(const String& element_tag) : Element(element_tag) {}

AccessibleElement::~AccessibleElement() = default;

void AccessibleElement::OnResize()
{
	Element::OnResize();
	AccessibleElementSupport::OnResize();
}

void AccessibleElement::OnLayout()
{
	Element::OnLayout();
	AccessibleElementSupport::OnLayout();
}

void AccessibleElement::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	Element::OnAttributeChange(changed_attributes);
	AccessibleElementSupport::OnAttributeChange();
}

void AccessibleElement::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	Element::OnPropertyChange(changed_properties);
	AccessibleElementSupport::OnPropertyChange(changed_properties);
}

void AccessibleElement::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	Element::OnPseudoClassChange(pseudo_class, activate);

	AccessibleElementSupport::OnPseudoClassChange(pseudo_class);
}

void AccessibleElement::OnChildAdd(Element* child)
{
	Element::OnChildAdd(child);
	AccessibleElementSupport::OnChildAdd(child);
}

void AccessibleElement::OnChildRemove(Element* child)
{
	Element::OnChildRemove(child);
	AccessibleElementSupport::OnChildRemove(child);
}

AccessibleElementDocument::AccessibleElementDocument(const String& element_tag) : ElementDocument(element_tag) {}

AccessibleElementDocument::~AccessibleElementDocument()
{
	// RmlUi destroys the document object before the Element base releases its
	// descendants. The bridge must therefore detach all element-owned state in
	// OnDocumentUnload while the complete subtree is still valid.
	RMLUI_ASSERT(document_accessibility_state.bound_elements.empty());
	RMLUI_ASSERT(document_accessibility_state.element_states.empty());
	RMLUI_ASSERT(document_accessibility_state.tracked_text_elements.empty());
	RMLUI_ASSERT(document_accessibility_state.relation_sources.empty());
	RMLUI_ASSERT(document_accessibility_state.relation_slots.empty());
}

AccessibilityPresentationMode AccessibleElementDocument::GetPresentationMode() const
{
	return GetAttribute<String>("data-a11y-presentation", "application") == "document" ?
		AccessibilityPresentationMode::Document : AccessibilityPresentationMode::Application;
}

void AccessibleElementDocument::OnResize()
{
	ElementDocument::OnResize();
	AccessibleElementSupport::OnResize();
}

void AccessibleElementDocument::OnLayout()
{
	ElementDocument::OnLayout();
	AccessibleElementSupport::OnLayout();
}

void AccessibleElementDocument::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementDocument::OnAttributeChange(changed_attributes);
	AccessibleElementSupport::OnAttributeChange();
	if (changed_attributes.count("data-a11y-presentation"))
		MarkDirty(AccessibilityDirtyFlag::Presentation | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementDocument::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementDocument::OnPropertyChange(changed_properties);
	AccessibleElementSupport::OnPropertyChange(changed_properties);
}

void AccessibleElementDocument::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	ElementDocument::OnPseudoClassChange(pseudo_class, activate);

	AccessibleElementSupport::OnPseudoClassChange(pseudo_class);
}

void AccessibleElementDocument::OnChildAdd(Element* child)
{
	ElementDocument::OnChildAdd(child);
	AccessibleElementSupport::OnChildAdd(child);
}

void AccessibleElementDocument::OnChildRemove(Element* child)
{
	ElementDocument::OnChildRemove(child);
	AccessibleElementSupport::OnChildRemove(child);
}

void AccessibleElementDocument::RebuildAccessibilityRelations()
{
	AccessibilityBridge* bridge = accessibility_state.GetBridge();
	if (!bridge)
		return;
	DocumentAccessibilityState& document_state = GetDocumentAccessibilityState();

	for (AccessibilityRelationSlot& slot : document_state.relation_slots)
	{
		if (auto* relation = std::get_if<AccessibilityRelation>(&slot))
			bridge->QueueDirtyElement(*relation->target, AccessibilityDirtyFlag::Semantics);
	}

	ClearAccessibilityRelations();
	for (ElementAccessibilityState* target : document_state.bound_elements)
		bridge->ResolveAccessibilityRelations(*target);
	bridge->ResolveNativeLabelRelations(*this);
	document_state.accessibility_relations_dirty = false;
}

void AccessibleElementDocument::ClearAccessibilityRelations()
{
	AccessibilityBridge* bridge = accessibility_state.GetBridge();
	if (!bridge)
		return;
	DocumentAccessibilityState& document_state = GetDocumentAccessibilityState();
	for (AccessibilityRelationSlot& slot : document_state.relation_slots)
	{
		if (auto* relation = std::get_if<AccessibilityRelation>(&slot))
			bridge->DestroyAccessibilityRelation(*relation);
	}
	document_state.relation_sources.clear();
	document_state.relation_slots.clear();
	document_state.first_free_relation_slot = std::numeric_limits<std::size_t>::max();
}

void AccessibleElementDocument::CollectChangedTextElements(std::vector<Element*>& affected_elements)
{
	AccessibilityBridge* bridge = accessibility_state.GetBridge();
	if (!bridge)
		return;
	auto& tracked_text_elements = GetDocumentAccessibilityState().tracked_text_elements;
	for (auto iterator = tracked_text_elements.begin(); iterator != tracked_text_elements.end();)
	{
		auto* text_element = rmlui_dynamic_cast<ElementText*>(iterator->element.get());
		if (!text_element)
		{
			iterator = tracked_text_elements.erase(iterator);
			continue;
		}

		if (iterator->text != text_element->GetText())
		{
			iterator->text = text_element->GetText();
			if (Element* parent_element = text_element->GetParentNode())
			{
				bridge->InvalidateAccessibilityDependents(*parent_element, false);
				bridge->AddAffectedElement(affected_elements, bridge->FindAccessibleAncestor(parent_element));
			}
		}
		++iterator;
	}
}

bool AccessibleElementDocument::CollectChangedGeometry(std::vector<AccessibilityNodeId>& changed_node_ids)
{
	AccessibilityBridge* bridge = accessibility_state.GetBridge();
	if (!bridge)
		return false;
	Detail::ContextAccessibilityState* context_state = GetDocumentAccessibilityState().context_state;
	if (!context_state)
		return false;
	bool geometry_changed = false;
	for (ElementAccessibilityState* state : GetDocumentAccessibilityState().bound_elements)
	{
		if (!state || !bridge->IsElementIncludedInAccessibilityTree(state->element))
			continue;

		AccessibilityBridge::NodeSnapshot* snapshot =
			bridge->FindNodeSnapshot(*context_state, state->GetNodeId());
		if (!snapshot)
			continue;

		Rectanglef bounds;
		const bool has_bounds = bridge->GetElementBounds(state->element, bounds);
		if (snapshot->has_bounds == has_bounds && (!has_bounds || snapshot->bounds == bounds))
			continue;

		snapshot->has_bounds = has_bounds;
		if (has_bounds)
			snapshot->bounds = bounds;

		if (std::find(changed_node_ids.begin(), changed_node_ids.end(), state->GetNodeId()) == changed_node_ids.end())
			changed_node_ids.push_back(state->GetNodeId());

		if (state->document_text_run_node_id != 0)
		{
			AccessibilityBridge::NodeSnapshot* run_snapshot =
				bridge->FindNodeSnapshot(*context_state, state->document_text_run_node_id);
			if (run_snapshot &&
				(run_snapshot->has_bounds != has_bounds || (has_bounds && run_snapshot->bounds != bounds)))
			{
				run_snapshot->has_bounds = has_bounds;
				if (has_bounds)
					run_snapshot->bounds = bounds;
				if (std::find(changed_node_ids.begin(), changed_node_ids.end(), state->document_text_run_node_id) ==
					changed_node_ids.end())
					changed_node_ids.push_back(state->document_text_run_node_id);
				geometry_changed = true;
			}
		}
		geometry_changed = true;
	}
	return geometry_changed;
}

} // namespace Rml
