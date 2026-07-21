#include "AccessibilityBridge.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Log.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <accesskit.h>

#include <algorithm>
#include <cctype>
#include <utility>

#if ((defined(__linux__) || defined(__DragonFly__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)) && !defined(__ANDROID__))
	#define RMLUI_ACCESSKIT_UNIX
#endif

namespace Rml {

namespace {

constexpr accesskit_node_id accesskit_window_node_id = 0;

accesskit_role ToAccessKitRole(const String& role)
{
	if (role == "document")
		return ACCESSKIT_ROLE_DOCUMENT;
	if (role == "heading")
		return ACCESSKIT_ROLE_HEADING;
	if (role == "paragraph")
		return ACCESSKIT_ROLE_PARAGRAPH;
	if (role == "button")
		return ACCESSKIT_ROLE_BUTTON;

	return ACCESSKIT_ROLE_GENERIC_CONTAINER;
}

} // namespace

AccessibilityBridge::AccessibilityBridge(AccessibilityWakeCallback new_wake_callback, void* new_wake_callback_userdata) :
	wake_callback(new_wake_callback), wake_callback_userdata(new_wake_callback_userdata)
{
	Factory::RegisterElementInstancer("*", &element_instancer);
	Factory::RegisterElementInstancer("body", &document_instancer);
}

AccessibilityBridge::~AccessibilityBridge()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_free(accesskit_adapter);
#endif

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

void AccessibilityBridge::SetWindowFocus(bool is_focused)
{
	window_focused = is_focused;

#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_update_window_focus_state(accesskit_adapter, is_focused);
#endif
}

bool AccessibilityBridge::ProcessPendingActions()
{
	std::vector<PendingAction> actions;
	{
		const std::lock_guard lock(pending_action_mutex);
		actions.swap(pending_actions);
	}

	if (!document)
		return false;

	bool handled_action = false;
	for (const PendingAction& action : actions)
	{
		Element* target = FindElementByNodeId(*document.get(), action.target);
		if (!target)
			continue;

		switch (action.type)
		{
		case PendingActionType::Focus:
			handled_action |= target->Focus(true);
			break;
		case PendingActionType::Click:
			target->Click();
			handled_action = true;
			break;
		}
	}

	return handled_action;
}

void AccessibilityBridge::Update()
{
	std::vector<Element*> affected_elements;
	std::vector<AccessibilityNodeId> inaccessible_node_ids;
	while (dirty_head)
	{
		ElementAccessibilityState& state = *dirty_head;
		const AccessibilityDirtyFlag dirty_flags = state.dirty_flags;
		RemoveDirtyElement(state);
		state.dirty_flags = AccessibilityDirtyFlag::None;

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Children))
			AddAffectedElement(affected_elements, FindAccessibleAncestor(&state.element));

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Subtree))
		{
			AddAffectedElement(affected_elements, FindAccessibleAncestor(state.element.GetParentNode()));
			CollectAccessibleSubtree(state.element, affected_elements);
		}

		if (HasAnyAccessibilityDirtyFlag(dirty_flags, AccessibilityDirtyFlag::Semantics) &&
			GetAccessibilityRole(state.element).empty())
			inaccessible_node_ids.push_back(state.node_id);
	}

	CollectChangedTextElements(affected_elements);

	bool tree_changed = false;
	{
		const std::lock_guard lock(snapshot_mutex);
		for (const AccessibilityNodeId node_id : removed_node_ids)
			RemoveNodeSnapshot(node_id);
		removed_node_ids.clear();

		for (const AccessibilityNodeId node_id : inaccessible_node_ids)
			RemoveNodeSnapshot(node_id);

		pending_node_update.clear();
		for (Element* element : affected_elements)
			tree_changed |= UpdateNodeSnapshot(BuildNodeSnapshot(*element), pending_node_update);

		if (tree_changed)
			LogUpdate(pending_node_update);
	}

	const bool focus_changed = UpdateFocusedNodeId();
	InitialiseAccessKit();
	if (tree_changed || focus_changed)
		PublishAccessKitUpdate();

	{
		const std::lock_guard lock(snapshot_mutex);
		pending_node_update.clear();
	}
}

void AccessibilityBridge::BindSubtree(Element& element)
{
	if (auto* text_element = rmlui_dynamic_cast<ElementText*>(&element))
		TrackTextElement(*text_element);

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

	if (auto* text_element = rmlui_dynamic_cast<ElementText*>(&element))
		UntrackTextElement(*text_element);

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
	removed_node_ids.push_back(state.node_id);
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

void AccessibilityBridge::TrackTextElement(ElementText& element)
{
	const auto iterator = std::find_if(tracked_text_elements.begin(), tracked_text_elements.end(),
		[&element](const TrackedTextElement& tracked) { return tracked.element.get() == &element; });
	if (iterator == tracked_text_elements.end())
		tracked_text_elements.push_back({element.GetObserverPtr(), element.GetText()});
}

void AccessibilityBridge::UntrackTextElement(ElementText& element)
{
	std::erase_if(tracked_text_elements,
		[&element](const TrackedTextElement& tracked) { return tracked.element.get() == &element; });
}

void AccessibilityBridge::CollectChangedTextElements(std::vector<Element*>& affected_elements)
{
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
			AddAffectedElement(affected_elements, FindAccessibleAncestor(text_element->GetParentNode()));
		}
		++iterator;
	}
}

Element* AccessibilityBridge::FindAccessibleAncestor(Element* element) const
{
	while (element)
	{
		const ElementAccessibilityState* state = GetElementAccessibilityState(element);
		if (state && state->GetNodeId() != 0 && !GetAccessibilityRole(*element).empty())
			return element;
		element = element->GetParentNode();
	}
	return nullptr;
}

void AccessibilityBridge::AddAffectedElement(std::vector<Element*>& affected_elements, Element* element) const
{
	if (!element || std::find(affected_elements.begin(), affected_elements.end(), element) != affected_elements.end())
		return;
	affected_elements.push_back(element);
}

void AccessibilityBridge::CollectAccessibleSubtree(Element& element, std::vector<Element*>& affected_elements) const
{
	if (ElementAccessibilityState* state = GetElementAccessibilityState(&element);
		state && state->GetNodeId() != 0 && !GetAccessibilityRole(element).empty())
		AddAffectedElement(affected_elements, &element);

	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
		CollectAccessibleSubtree(*element.GetChild(i), affected_elements);
}

AccessibilityBridge::NodeSnapshot AccessibilityBridge::BuildNodeSnapshot(Element& element) const
{
	NodeSnapshot node;
	if (const ElementAccessibilityState* state = GetElementAccessibilityState(&element))
		node.id = state->GetNodeId();
	node.role = GetAccessibilityRole(element);
	node.name = GetAccessibleName(element);

	const String& tag_name = element.GetTagName();
	if (node.role == "heading" && tag_name.size() == 2 && tag_name[0] == 'h' && tag_name[1] >= '1' &&
		tag_name[1] <= '6')
		node.level = std::size_t(tag_name[1] - '0');

	AppendSnapshotChildren(element, node.children);
	return node;
}

void AccessibilityBridge::AppendSnapshotChildren(Element& element, std::vector<AccessibilityNodeId>& children) const
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child)
			continue;

		if (!GetAccessibilityRole(*child).empty())
		{
			if (const ElementAccessibilityState* state = GetElementAccessibilityState(child); state && state->GetNodeId() != 0)
				children.push_back(state->GetNodeId());
		}
		else
		{
			AppendSnapshotChildren(*child, children);
		}
	}
}

bool AccessibilityBridge::UpdateNodeSnapshot(NodeSnapshot node, std::vector<NodeSnapshot>& changed_nodes)
{
	auto iterator = std::find_if(node_snapshot.begin(), node_snapshot.end(),
		[&node](const NodeSnapshot& existing) { return existing.id == node.id; });
	if (iterator != node_snapshot.end() && iterator->role == node.role && iterator->name == node.name &&
		iterator->level == node.level && iterator->children == node.children)
		return false;

	if (iterator == node_snapshot.end())
		node_snapshot.push_back(node);
	else
		*iterator = node;
	changed_nodes.push_back(std::move(node));
	return true;
}

void AccessibilityBridge::RemoveNodeSnapshot(AccessibilityNodeId node_id)
{
	std::erase_if(node_snapshot, [node_id](const NodeSnapshot& node) { return node.id == node_id; });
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

void AccessibilityBridge::LogUpdate(const std::vector<NodeSnapshot>& changed_nodes) const
{
	Log::Message(Log::LT_INFO, "Accessibility tree updated (%zu changed nodes, %zu total):", changed_nodes.size(), node_snapshot.size());
	for (const NodeSnapshot& node : changed_nodes)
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

Element* AccessibilityBridge::FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const
{
	if (const ElementAccessibilityState* state = GetElementAccessibilityState(&element); state && state->GetNodeId() == node_id)
		return &element;

	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		if (Element* result = FindElementByNodeId(*element.GetChild(i), node_id))
			return result;
	}

	return nullptr;
}

AccessibilityNodeId AccessibilityBridge::GetFocusedNodeId() const
{
	if (!document)
		return accesskit_window_node_id;

	Element* element = document->GetContext()->GetFocusElement();
	while (element)
	{
		const ElementAccessibilityState* state = GetElementAccessibilityState(element);
		if (state && !GetAccessibilityRole(*element).empty())
			return state->GetNodeId();
		element = element->GetParentNode();
	}

	return accesskit_window_node_id;
}

bool AccessibilityBridge::UpdateFocusedNodeId()
{
	const AccessibilityNodeId new_focus = GetFocusedNodeId();
	const std::lock_guard lock(snapshot_mutex);
	if (focused_node_id == new_focus)
		return false;
	focused_node_id = new_focus;
	return true;
}

void AccessibilityBridge::InitialiseAccessKit()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter || node_snapshot.empty())
		return;

	accesskit_adapter = accesskit_unix_adapter_new(
		HandleAccessKitActivation, this, HandleAccessKitAction, this, HandleAccessKitDeactivation, this);
	accesskit_unix_adapter_update_window_focus_state(accesskit_adapter, window_focused);
#endif
}

void AccessibilityBridge::PublishAccessKitUpdate()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_update_if_active(accesskit_adapter, HandleAccessKitUpdate, this);
#endif
}

accesskit_node* AccessibilityBridge::BuildAccessKitNode(const NodeSnapshot& snapshot_node) const
{
	accesskit_node* node = accesskit_node_new(ToAccessKitRole(snapshot_node.role));
	if (!snapshot_node.name.empty())
		accesskit_node_set_label(node, snapshot_node.name.c_str());
	if (snapshot_node.level != 0)
		accesskit_node_set_level(node, snapshot_node.level);
	if (snapshot_node.role == "button")
	{
		accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
		accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK);
	}
	for (const AccessibilityNodeId child_id : snapshot_node.children)
		accesskit_node_push_child(node, child_id);
	return node;
}

accesskit_tree_update* AccessibilityBridge::BuildAccessKitInitialTree() const
{
	const std::lock_guard lock(snapshot_mutex);
	const std::size_t node_count = node_snapshot.size() + 1;
	accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(node_count, focused_node_id);

	accesskit_tree* tree = accesskit_tree_new(accesskit_window_node_id);
	accesskit_tree_set_toolkit_name(tree, "RmlUi");
	accesskit_tree_update_set_tree(update, tree);

	accesskit_node* window_node = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
	accesskit_node_set_label(window_node, "LEGE");
	const auto document_iterator = std::find_if(node_snapshot.begin(), node_snapshot.end(),
		[](const NodeSnapshot& node) { return node.role == "document"; });
	if (document_iterator != node_snapshot.end())
		accesskit_node_push_child(window_node, document_iterator->id);
	accesskit_tree_update_push_node(update, accesskit_window_node_id, window_node);

	for (const NodeSnapshot& snapshot_node : node_snapshot)
		accesskit_tree_update_push_node(update, snapshot_node.id, BuildAccessKitNode(snapshot_node));

	return update;
}

accesskit_tree_update* AccessibilityBridge::BuildAccessKitUpdate() const
{
	const std::lock_guard lock(snapshot_mutex);
	accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(pending_node_update.size(), focused_node_id);
	for (const NodeSnapshot& snapshot_node : pending_node_update)
		accesskit_tree_update_push_node(update, snapshot_node.id, BuildAccessKitNode(snapshot_node));
	return update;
}

accesskit_tree_update* AccessibilityBridge::HandleAccessKitActivation(void* userdata)
{
	return static_cast<AccessibilityBridge*>(userdata)->BuildAccessKitInitialTree();
}

accesskit_tree_update* AccessibilityBridge::HandleAccessKitUpdate(void* userdata)
{
	return static_cast<AccessibilityBridge*>(userdata)->BuildAccessKitUpdate();
}

void AccessibilityBridge::HandleAccessKitAction(accesskit_action_request* request, void* userdata)
{
	AccessibilityBridge& bridge = *static_cast<AccessibilityBridge*>(userdata);
	PendingAction pending_action;
	pending_action.target = request->target_node;

	if (request->action == ACCESSKIT_ACTION_FOCUS)
		pending_action.type = PendingActionType::Focus;
	else if (request->action == ACCESSKIT_ACTION_CLICK)
		pending_action.type = PendingActionType::Click;
	else
	{
		accesskit_action_request_free(request);
		return;
	}

	AccessibilityWakeCallback callback = nullptr;
	void* callback_userdata = nullptr;
	{
		const std::lock_guard lock(bridge.pending_action_mutex);
		// The transition from empty to non-empty is sufficient to coalesce wake-ups. Swapping the
		// queue during processing makes the next concurrently queued action responsible for waking again.
		if (bridge.pending_actions.empty())
		{
			callback = bridge.wake_callback;
			callback_userdata = bridge.wake_callback_userdata;
		}
		bridge.pending_actions.push_back(pending_action);
	}

	accesskit_action_request_free(request);
	if (callback)
		callback(callback_userdata);
}

void AccessibilityBridge::HandleAccessKitDeactivation(void* userdata)
{
	(void)userdata;
}

} // namespace Rml
