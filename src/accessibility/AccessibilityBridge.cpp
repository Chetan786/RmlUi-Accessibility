#include "AccessibilityBridge.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Log.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <cctype>

namespace Rml {

AccessibilityBridge::AccessibilityBridge()
{
	Factory::RegisterElementInstancer("*", &element_instancer);
	Factory::RegisterElementInstancer("body", &document_instancer);
}

AccessibilityBridge::~AccessibilityBridge()
{
	while (dirty_head)
		RemoveDirtyElement(*dirty_head);
}

void AccessibilityBridge::AttachDocument(ElementDocument& new_document)
{
	if (document)
		UnbindSubtree(*document.get());

	document = new_document.GetObserverPtr();
	BindSubtree(new_document);
}

void AccessibilityBridge::Update()
{
	bool tree_changed = false;
	while (dirty_head)
	{
		ElementAccessibilityState& state = *dirty_head;
		RemoveDirtyElement(state);
		state.dirty_flags = AccessibilityDirtyFlag::None;
		tree_changed = true;
	}

	if (!tree_changed)
		return;

	BuildDebugTree();
	LogDebugTree();
}

void AccessibilityBridge::BindSubtree(Element& element)
{
	if (ElementAccessibilityState* state = GetElementAccessibilityState(&element))
		BindElement(*state);

	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
		BindSubtree(*element.GetChild(i));
}

void AccessibilityBridge::UnbindSubtree(Element& element)
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
		UnbindSubtree(*element.GetChild(i));

	if (ElementAccessibilityState* state = GetElementAccessibilityState(&element))
		UnbindElement(*state);
}

void AccessibilityBridge::BindElement(ElementAccessibilityState& state)
{
	if (state.bridge == this)
		return;

	if (state.bridge)
		state.bridge->UnbindElement(state);

	state.bridge = this;
	state.node_id = next_node_id++;
	QueueDirtyElement(state,
		AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Children);
}

void AccessibilityBridge::UnbindElement(ElementAccessibilityState& state)
{
	if (state.bridge != this)
		return;

	RemoveDirtyElement(state);
	state.dirty_flags = AccessibilityDirtyFlag::None;
	state.node_id = 0;
	state.bridge = nullptr;
}

void AccessibilityBridge::QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags)
{
	state.dirty_flags |= dirty_flags;
	if (state.dirty_link.previous_next)
		return;

	state.dirty_link.next = dirty_head;
	if (dirty_head)
		dirty_head->dirty_link.previous_next = &state.dirty_link.next;
	dirty_head = &state;
	state.dirty_link.previous_next = &dirty_head;
}

void AccessibilityBridge::RemoveDirtyElement(ElementAccessibilityState& state)
{
	if (!state.dirty_link.previous_next)
		return;

	*state.dirty_link.previous_next = state.dirty_link.next;
	if (state.dirty_link.next)
		state.dirty_link.next->dirty_link.previous_next = state.dirty_link.previous_next;

	state.dirty_link.previous_next = nullptr;
	state.dirty_link.next = nullptr;
}

void AccessibilityBridge::BuildDebugTree()
{
	debug_nodes.clear();
	if (document)
		BuildDebugNode(*document.get());
}

AccessibilityNodeId AccessibilityBridge::BuildDebugNode(Element& element)
{
	ElementAccessibilityState* state = GetElementAccessibilityState(&element);
	if (!state || state->GetNodeId() == 0)
		return 0;

	DebugNode node;
	node.id = state->GetNodeId();
	node.role = GetAccessibilityRole(element);
	node.name = GetAccessibleName(element);

	debug_nodes.push_back(std::move(node));
	const std::size_t node_index = debug_nodes.size() - 1;
	AppendDebugChildren(element, node_index);
	return debug_nodes[node_index].id;
}

void AccessibilityBridge::AppendDebugChildren(Element& element, std::size_t parent_node_index)
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child)
			continue;

		if (!GetAccessibilityRole(*child).empty())
		{
			const AccessibilityNodeId child_id = BuildDebugNode(*child);
			if (child_id != 0)
				debug_nodes[parent_node_index].children.push_back(child_id);
		}
		else
		{
			AppendDebugChildren(*child, parent_node_index);
		}
	}
}

String AccessibilityBridge::GetAccessibilityRole(const Element& element) const
{
	const String explicit_role = element.GetAttribute<String>("data-a11y-role", "");
	if (!explicit_role.empty())
		return explicit_role;

	const String& tag = element.GetTagName();
	if (tag == "body")
		return "document";
	if (tag == "button")
		return "button";
	if (tag == "p")
		return "paragraph";
	if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6')
		return "heading";

	return {};
}

String AccessibilityBridge::GetAccessibleName(const Element& element) const
{
	const String explicit_name = element.GetAttribute<String>("data-a11y-label", "");
	if (!explicit_name.empty())
		return explicit_name;

	String raw_text;
	AppendAccessibleText(element, &element, raw_text);

	String result;
	result.reserve(raw_text.size());
	bool pending_space = false;
	for (const unsigned char character : raw_text)
	{
		if (std::isspace(character))
		{
			pending_space = !result.empty();
			continue;
		}

		if (pending_space)
			result.push_back(' ');
		result.push_back(char(character));
		pending_space = false;
	}

	return result;
}

void AccessibilityBridge::AppendAccessibleText(const Element& element, const Element* name_root, String& text) const
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		const Element* child = element.GetChild(i);
		if (!child)
			continue;

		if (const auto* text_element = rmlui_dynamic_cast<const ElementText*>(child))
		{
			text += text_element->GetText();
			continue;
		}

		if (child != name_root && !GetAccessibilityRole(*child).empty())
			continue;

		AppendAccessibleText(*child, name_root, text);
	}
}

void AccessibilityBridge::LogDebugTree() const
{
	Log::Message(Log::LT_INFO, "Accessibility tree rebuilt (%zu nodes):", debug_nodes.size());
	for (const DebugNode& node : debug_nodes)
	{
		String child_ids;
		for (AccessibilityNodeId child_id : node.children)
		{
			if (!child_ids.empty())
				child_ids += ", ";
			child_ids += CreateString("%llu", static_cast<unsigned long long>(child_id));
		}

		Log::Message(Log::LT_INFO, "  node=%llu role=%s name=\"%s\" children=[%s]",
			static_cast<unsigned long long>(node.id), node.role.c_str(), node.name.c_str(), child_ids.c_str());
	}
}

} // namespace Rml
