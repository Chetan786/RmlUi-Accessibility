#include "DocumentAccessibilityState.h"

#include "AccessibleElement.h"
#include "Detail/ContextAccessibilityState.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>

#include <algorithm>
#include <cctype>
#include <limits>

namespace Rml {

namespace {

constexpr std::size_t invalid_relation_slot = std::numeric_limits<std::size_t>::max();

int GetNumAccessibilityChildren(const Element& element)
{
	// RmlUi's select popup is a non-DOM implementation child. It still represents
	// the control's accessible options, unlike the implementation children of most controls.
	return element.GetNumChildren(element.GetTagName() == "select");
}

bool IsLabelableElement(const Element& element)
{
	const String& tag = element.GetTagName();
	return tag == "button" || tag == "input" || tag == "textarea" || tag == "progress" || tag == "progressbar" ||
		tag == "select";
}

Element* FindFirstLabelableDescendant(Element& element)
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (child && IsLabelableElement(*child))
			return child;
		if (child)
		{
			if (Element* result = FindFirstLabelableDescendant(*child))
				return result;
		}
	}
	return nullptr;
}

} // namespace

AccessibilityRelationSource::AccessibilityRelationSource(Element& source_element) : element(source_element.GetObserverPtr()) {}

ElementAccessibilityState* DocumentAccessibilityState::FindElementState(Element& element)
{
	const auto iterator = element_states.find(&element);
	if (iterator != element_states.end())
		return iterator->second;

	ElementAccessibilityState* result = ElementAccessibilityState::Discover(element);
	if (result)
		RegisterElementState(*result);
	return result;
}

const ElementAccessibilityState* DocumentAccessibilityState::FindElementState(const Element& element) const
{
	return const_cast<DocumentAccessibilityState*>(this)->FindElementState(const_cast<Element&>(element));
}

void DocumentAccessibilityState::RegisterElementState(ElementAccessibilityState& state)
{
	const auto [iterator, inserted] = element_states.emplace(&state.owner_element, &state);
	RMLUI_ASSERT(inserted || iterator->second == &state);
	state.registered_document = this;
}

void DocumentAccessibilityState::UnregisterElementState(ElementAccessibilityState& state)
{
	const auto iterator = element_states.find(&state.owner_element);
	if (iterator != element_states.end() && iterator->second == &state)
		element_states.erase(iterator);
	if (state.registered_document == this)
		state.registered_document = nullptr;
}

void DocumentAccessibilityState::BindSubtree(Element& element)
{
	accessibility_relations_dirty = true;
	radio_groups_dirty = true;

	if (auto* text_element = rmlui_dynamic_cast<ElementText*>(&element))
		TrackTextElement(*text_element);

	if (ElementAccessibilityState* state = FindElementState(element))
		state->Bind();

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
		BindSubtree(*element.GetChild(i));
}

void DocumentAccessibilityState::UnbindSubtree(Element& element)
{
	accessibility_relations_dirty = true;
	radio_groups_dirty = true;
	RemoveRelationSource(&element, true);

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
		UnbindSubtree(*element.GetChild(i));

	if (auto* text_element = rmlui_dynamic_cast<ElementText*>(&element))
		UntrackTextElement(*text_element);

	if (ElementAccessibilityState* state = FindElementState(element))
		state->Unbind();
}

void DocumentAccessibilityState::ResolveRelations(ElementAccessibilityState& target)
{
	auto resolve_id_references = [this, &target](const char* attribute_name, AccessibilityRelationType type) {
		const String references = target.owner_element.GetAttribute<String>(attribute_name, "");
		std::size_t offset = 0;
		while (offset < references.size())
		{
			while (offset < references.size() && std::isspace(static_cast<unsigned char>(references[offset])))
				++offset;
			const std::size_t id_begin = offset;
			while (offset < references.size() && !std::isspace(static_cast<unsigned char>(references[offset])))
				++offset;
			if (id_begin == offset)
				continue;

			const String id = references.substr(id_begin, offset - id_begin);
			if (ElementDocument* owner_document = target.owner_element.GetOwnerDocument())
			{
				if (Element* source = owner_document->GetElementById(id))
					CreateRelation(type, *source, target);
			}
		}
	};

	resolve_id_references("aria-labelledby", AccessibilityRelationType::LabelledBy);
	resolve_id_references("aria-describedby", AccessibilityRelationType::DescribedBy);
	resolve_id_references("aria-controls", AccessibilityRelationType::Controls);
	resolve_id_references("aria-owns", AccessibilityRelationType::Owns);
}

void DocumentAccessibilityState::ResolveNativeLabelRelations(Element& element)
{
	if (element.GetTagName() == "label")
	{
		const String target_id = element.GetAttribute<String>("for", "");
		Element* target_element = !target_id.empty() ? element.GetElementById(target_id) : FindFirstLabelableDescendant(element);
		if (target_element == &element)
			target_element = nullptr;
		if (target_element)
		{
			if (ElementAccessibilityState* target = FindElementState(*target_element); target && target->node_id != 0)
				CreateRelation(AccessibilityRelationType::Label, element, *target);
		}
	}

	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
		ResolveNativeLabelRelations(*element.GetChild(i));
}

void DocumentAccessibilityState::CreateRelation(
	AccessibilityRelationType type, Element& source_element, ElementAccessibilityState& target)
{
	if (source_element.GetOwnerDocument() != target.owner_element.GetOwnerDocument())
		return;

	for (AccessibilityRelation* relation = target.relations_head; relation; relation = relation->target_link.next)
	{
		if (relation->type == type && relation->source->element.get() == &source_element)
			return;
	}

	auto [source_iterator, inserted] = relation_sources.try_emplace(&source_element, source_element);
	(void)inserted;
	AccessibilityRelationSource& source = source_iterator->second;

	std::size_t slot_index = 0;
	if (first_free_relation_slot != invalid_relation_slot)
	{
		// Remove the head slot from the free list and construct the relation in place.
		slot_index = first_free_relation_slot;
		AccessibilityRelationSlot& slot = relation_slots[slot_index];
		first_free_relation_slot = std::get<std::size_t>(slot);
		slot.emplace<AccessibilityRelation>(type, &source, &target, slot_index);
	}
	else
	{
		slot_index = relation_slots.size();
		relation_slots.emplace_back(std::in_place_type<std::size_t>, invalid_relation_slot);
		relation_slots.back().emplace<AccessibilityRelation>(type, &source, &target, slot_index);
	}

	AccessibilityRelation& relation = std::get<AccessibilityRelation>(relation_slots[slot_index]);
	relation.source_link.next = source.dependents_head;
	if (source.dependents_head)
		source.dependents_head->source_link.previous_next = &relation.source_link.next;
	source.dependents_head = &relation;
	relation.source_link.previous_next = &source.dependents_head;

	relation.target_link.previous_next = target.relations_tail_next;
	*target.relations_tail_next = &relation;
	target.relations_tail_next = &relation.target_link.next;

	target.MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void DocumentAccessibilityState::DestroyRelation(AccessibilityRelation& relation)
{
	*relation.source_link.previous_next = relation.source_link.next;
	if (relation.source_link.next)
		relation.source_link.next->source_link.previous_next = relation.source_link.previous_next;

	*relation.target_link.previous_next = relation.target_link.next;
	if (relation.target_link.next)
		relation.target_link.next->target_link.previous_next = relation.target_link.previous_next;
	else
		relation.target->relations_tail_next = relation.target_link.previous_next;

	const std::size_t slot_index = relation.slot_index;
	// Destroy the relation and return its stable deque slot to the free-list head.
	relation_slots[slot_index].emplace<std::size_t>(first_free_relation_slot);
	first_free_relation_slot = slot_index;
}

void DocumentAccessibilityState::DestroyRelations(ElementAccessibilityState& target)
{
	while (target.relations_head)
		DestroyRelation(*target.relations_head);
}

void DocumentAccessibilityState::RemoveRelationSource(Element* source_element, bool invalidate_dependents)
{
	if (!source_element)
		return;
	const auto source_iterator = relation_sources.find(source_element);
	if (source_iterator == relation_sources.end())
		return;

	AccessibilityRelationSource& source = source_iterator->second;
	while (source.dependents_head)
	{
		AccessibilityRelation& relation = *source.dependents_head;
		if (invalidate_dependents)
			relation.target->MarkDirty(AccessibilityDirtyFlag::Semantics);
		DestroyRelation(relation);
	}
	relation_sources.erase(source_iterator);
	accessibility_relations_dirty = true;
}

void DocumentAccessibilityState::InvalidateDependents(Element& changed_element, bool include_descendant_sources)
{
	for (Element* element = &changed_element; element; element = element->GetParentNode())
	{
		const auto source_iterator = relation_sources.find(element);
		if (source_iterator != relation_sources.end())
			InvalidateRelationSource(source_iterator->second);
	}

	if (include_descendant_sources)
	{
		for (auto& [element, source] : relation_sources)
		{
			if (element != &changed_element && changed_element.Contains(element))
				InvalidateRelationSource(source);
		}
	}
}

void DocumentAccessibilityState::InvalidateRelationSource(AccessibilityRelationSource& source)
{
	if (source.propagation_generation == relation_propagation_generation)
		return;
	source.propagation_generation = relation_propagation_generation;

	for (AccessibilityRelation* relation = source.dependents_head; relation; relation = relation->source_link.next)
		relation->target->MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void DocumentAccessibilityState::TrackTextElement(ElementText& element)
{
	const auto iterator = std::find_if(tracked_text_elements.begin(), tracked_text_elements.end(),
		[&element](const TrackedAccessibilityTextElement& tracked) { return tracked.element.get() == &element; });
	if (iterator == tracked_text_elements.end())
		tracked_text_elements.push_back({element.GetObserverPtr(), element.GetText()});
}

void DocumentAccessibilityState::UntrackTextElement(ElementText& element)
{
	std::erase_if(tracked_text_elements,
		[&element](const TrackedAccessibilityTextElement& tracked) { return tracked.element.get() == &element; });
}

void DocumentAccessibilityState::ReconcileAccessibleSubtree(
	Element& element, Vector<Element*>& affected_elements, Vector<AccessibilityNodeId>& inaccessible_node_ids)
{
	if (ElementAccessibilityState* state = FindElementState(element); state && state->node_id != 0)
	{
		if (state->IsIncludedInAccessibilityTree())
			affected_elements.push_back(&element);
		else if (state->GetRoleValue() != Detail::AccessibilityRole::None)
		{
			inaccessible_node_ids.push_back(state->node_id);
			for (const AccessibilityNodeId text_run_node_id : state->text_run_node_ids)
				inaccessible_node_ids.push_back(text_run_node_id);
			if (state->document_text_run_node_id != 0)
				inaccessible_node_ids.push_back(state->document_text_run_node_id);
		}
	}

	const int num_children = GetNumAccessibilityChildren(element);
	for (int i = 0; i < num_children; ++i)
		ReconcileAccessibleSubtree(*element.GetChild(i), affected_elements, inaccessible_node_ids);
}

} // namespace Rml
