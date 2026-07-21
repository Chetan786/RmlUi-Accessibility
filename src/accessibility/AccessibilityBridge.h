#pragma once

#include "AccessibleElement.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/ObserverPtr.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <mutex>
#include <vector>

struct accesskit_action_request;
struct accesskit_tree_update;
struct accesskit_unix_adapter;

namespace Rml {

/// Called from an AccessKit worker thread when pending actions need main-thread processing.
using AccessibilityWakeCallback = void (*)(void* userdata);

class AccessibilityBridge {
public:
	explicit AccessibilityBridge(AccessibilityWakeCallback wake_callback = nullptr, void* wake_callback_userdata = nullptr);
	~AccessibilityBridge();

	AccessibilityBridge(const AccessibilityBridge&) = delete;
	AccessibilityBridge& operator=(const AccessibilityBridge&) = delete;

	void AttachDocument(ElementDocument& document);
	void SetWindowFocus(bool is_focused);
	/// Execute and remove all pending AccessKit actions. Must be called on the RmlUi thread.
	bool ProcessPendingActions();
	void Update();

private:
	friend class ElementAccessibilityState;

	struct NodeSnapshot {
		AccessibilityNodeId id = 0;
		String role;
		String name;
		std::size_t level = 0;
		std::vector<AccessibilityNodeId> children;
	};

	enum class PendingActionType { Focus, Click };

	struct PendingAction {
		AccessibilityNodeId target = 0;
		PendingActionType type = PendingActionType::Focus;
	};

	void BindSubtree(Element& element);
	void UnbindSubtree(Element& element);
	void BindElement(ElementAccessibilityState& state);
	void UnbindElement(ElementAccessibilityState& state);
	void QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags);
	void RemoveDirtyElement(ElementAccessibilityState& state);

	void BuildSnapshot();
	AccessibilityNodeId BuildSnapshotNode(Element& element);
	void AppendSnapshotChildren(Element& element, std::size_t parent_node_index);
	String GetAccessibilityRole(const Element& element) const;
	String GetAccessibleName(const Element& element) const;
	void AppendAccessibleText(const Element& element, const Element* name_root, String& text) const;
	void LogSnapshot() const;
	Element* FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const;
	AccessibilityNodeId GetFocusedNodeId() const;
	void UpdateAccessKitFocus();
	void InitialiseAccessKit();
	accesskit_tree_update* BuildAccessKitInitialTree() const;
	accesskit_tree_update* BuildAccessKitFocusUpdate() const;
	static accesskit_tree_update* HandleAccessKitActivation(void* userdata);
	static accesskit_tree_update* HandleAccessKitFocusUpdate(void* userdata);
	static void HandleAccessKitAction(accesskit_action_request* request, void* userdata);
	static void HandleAccessKitDeactivation(void* userdata);

	ElementInstancerGeneric<AccessibleElement> element_instancer;
	ElementInstancerGeneric<AccessibleElementDocument> document_instancer;
	ObserverPtr<Element> document;
	ElementAccessibilityState* dirty_head = nullptr;
	AccessibilityNodeId next_node_id = 1;
	mutable std::mutex snapshot_mutex;
	std::vector<NodeSnapshot> node_snapshot;
	std::mutex pending_action_mutex;
	std::vector<PendingAction> pending_actions;
	AccessibilityWakeCallback wake_callback = nullptr;
	void* wake_callback_userdata = nullptr;
	accesskit_unix_adapter* accesskit_adapter = nullptr;
	AccessibilityNodeId focused_node_id = 0;
	bool window_focused = false;
};

} // namespace Rml
