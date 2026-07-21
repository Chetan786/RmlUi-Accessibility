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
	bool tree_changed = false;
	while (dirty_head)
	{
		ElementAccessibilityState& state = *dirty_head;
		RemoveDirtyElement(state);
		state.dirty_flags = AccessibilityDirtyFlag::None;
		tree_changed = true;
	}

	if (tree_changed)
	{
		const std::lock_guard lock(snapshot_mutex);
		BuildSnapshot();
		LogSnapshot();
	}

	UpdateAccessKitFocus();
	InitialiseAccessKit();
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

void AccessibilityBridge::BuildSnapshot()
{
	node_snapshot.clear();
	if (document)
		BuildSnapshotNode(*document.get());
}

AccessibilityNodeId AccessibilityBridge::BuildSnapshotNode(Element& element)
{
	ElementAccessibilityState* state = GetElementAccessibilityState(&element);
	if (!state || state->GetNodeId() == 0)
		return 0;

	NodeSnapshot node;
	node.id = state->GetNodeId();
	node.role = GetAccessibilityRole(element);
	node.name = GetAccessibleName(element);
	const String& tag_name = element.GetTagName();
	if (node.role == "heading" && tag_name.size() == 2 && tag_name[0] == 'h' && tag_name[1] >= '1' &&
		tag_name[1] <= '6')
		node.level = std::size_t(tag_name[1] - '0');

	node_snapshot.push_back(std::move(node));
	const std::size_t node_index = node_snapshot.size() - 1;
	AppendSnapshotChildren(element, node_index);
	return node_snapshot[node_index].id;
}

void AccessibilityBridge::AppendSnapshotChildren(Element& element, std::size_t parent_node_index)
{
	const int num_children = element.GetNumChildren();
	for (int i = 0; i < num_children; ++i)
	{
		Element* child = element.GetChild(i);
		if (!child)
			continue;

		if (!GetAccessibilityRole(*child).empty())
		{
			const AccessibilityNodeId child_id = BuildSnapshotNode(*child);
			if (child_id != 0)
				node_snapshot[parent_node_index].children.push_back(child_id);
		}
		else
		{
			AppendSnapshotChildren(*child, parent_node_index);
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

void AccessibilityBridge::LogSnapshot() const
{
	Log::Message(Log::LT_INFO, "Accessibility tree rebuilt (%zu nodes):", node_snapshot.size());
	for (const NodeSnapshot& node : node_snapshot)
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

void AccessibilityBridge::UpdateAccessKitFocus()
{
	const AccessibilityNodeId new_focus = GetFocusedNodeId();
	{
		const std::lock_guard lock(snapshot_mutex);
		if (focused_node_id == new_focus)
			return;
		focused_node_id = new_focus;
	}

#if defined(RMLUI_ACCESSKIT_UNIX)
	if (accesskit_adapter)
		accesskit_unix_adapter_update_if_active(accesskit_adapter, HandleAccessKitFocusUpdate, this);
#endif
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
	if (!node_snapshot.empty())
		accesskit_node_push_child(window_node, node_snapshot.front().id);
	accesskit_tree_update_push_node(update, accesskit_window_node_id, window_node);

	for (const NodeSnapshot& snapshot_node : node_snapshot)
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
		accesskit_tree_update_push_node(update, snapshot_node.id, node);
	}

	return update;
}

accesskit_tree_update* AccessibilityBridge::BuildAccessKitFocusUpdate() const
{
	const std::lock_guard lock(snapshot_mutex);
	return accesskit_tree_update_with_focus(focused_node_id);
}

accesskit_tree_update* AccessibilityBridge::HandleAccessKitActivation(void* userdata)
{
	return static_cast<AccessibilityBridge*>(userdata)->BuildAccessKitInitialTree();
}

accesskit_tree_update* AccessibilityBridge::HandleAccessKitFocusUpdate(void* userdata)
{
	return static_cast<AccessibilityBridge*>(userdata)->BuildAccessKitFocusUpdate();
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
