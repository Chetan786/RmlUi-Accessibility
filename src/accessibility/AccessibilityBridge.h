#pragma once

#include "AccessibleElement.h"
#include "AccessibleElementFormControlInput.h"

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
struct accesskit_node;
struct accesskit_tree_update;
struct accesskit_unix_adapter;

namespace Rml {

class ElementText;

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

	enum class LivePoliteness { Off, Polite, Assertive };

	struct NodeSnapshot {
		AccessibilityNodeId id = 0;
		String role;
		String name;
		String value;
		String placeholder;
		std::size_t level = 0;
		Rectanglef bounds;
		bool has_bounds = false;
		bool is_checked = false;
		bool is_disabled = false;
		bool has_live = false;
		LivePoliteness live = LivePoliteness::Off;
		bool is_live_atomic = false;
		bool has_text_selection = false;
		AccessibilityNodeId text_selection_anchor_node_id = 0;
		AccessibilityNodeId text_selection_focus_node_id = 0;
		std::size_t text_selection_anchor_offset = 0;
		std::size_t text_selection_focus_offset = 0;
		std::vector<std::uint8_t> character_lengths;
		std::vector<AccessibilityNodeId> children;
	};

	enum class PendingActionType { Focus, Click };

	struct PendingAction {
		AccessibilityNodeId target = 0;
		PendingActionType type = PendingActionType::Focus;
	};

	struct TrackedTextElement {
		ObserverPtr<Element> element;
		String text;
	};

	void BindSubtree(Element& element);
	void UnbindSubtree(Element& element);
	void BindElement(ElementAccessibilityState& state);
	void UnbindElement(ElementAccessibilityState& state);
	void QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags);
	void RemoveDirtyElement(ElementAccessibilityState& state);

	void TrackTextElement(ElementText& element);
	void UntrackTextElement(ElementText& element);
	void CollectChangedTextElements(std::vector<Element*>& affected_elements);
	Element* FindAccessibleAncestor(Element* element) const;
	void AddAffectedElement(std::vector<Element*>& affected_elements, Element* element) const;
	void CollectAccessibleSubtree(Element& element, std::vector<Element*>& affected_elements) const;
	bool GetElementBounds(Element& element, Rectanglef& bounds) const;
	bool CollectChangedGeometry(std::vector<NodeSnapshot>& changed_nodes);
	bool UpdateElementSnapshots(Element& element, std::vector<NodeSnapshot>& changed_nodes);
	NodeSnapshot BuildNodeSnapshot(Element& element);
	NodeSnapshot BuildTextRunSnapshot(ElementFormControlInput& input, AccessibilityNodeId node_id) const;
	void AppendSnapshotChildren(Element& element, std::vector<AccessibilityNodeId>& children) const;
	bool UpdateNodeSnapshot(NodeSnapshot node, std::vector<NodeSnapshot>& changed_nodes);
	void RemoveNodeSnapshot(AccessibilityNodeId node_id);
	String GetAccessibilityRole(const Element& element) const;
	String GetAccessibleName(const Element& element) const;
	void AppendAccessibleText(const Element& element, const Element* name_root, String& text) const;
	void LogUpdate(const std::vector<NodeSnapshot>& changed_nodes) const;
	Element* FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const;
	AccessibilityNodeId GetFocusedNodeId() const;
	bool UpdateFocusedNodeId();
	void InitialiseAccessKit();
	void PublishAccessKitUpdate();
	accesskit_node* BuildAccessKitNode(const NodeSnapshot& snapshot_node) const;
	accesskit_tree_update* BuildAccessKitInitialTree() const;
	accesskit_tree_update* BuildAccessKitUpdate() const;
	static accesskit_tree_update* HandleAccessKitActivation(void* userdata);
	static accesskit_tree_update* HandleAccessKitUpdate(void* userdata);
	static void HandleAccessKitAction(accesskit_action_request* request, void* userdata);
	static void HandleAccessKitDeactivation(void* userdata);

	ElementInstancerGeneric<AccessibleElement> element_instancer;
	ElementInstancerGeneric<AccessibleElementDocument> document_instancer;
	ElementInstancerGeneric<AccessibleElementFormControlInput> input_instancer;
	ObserverPtr<Element> document;
	ElementAccessibilityState* dirty_head = nullptr;
	std::vector<ElementAccessibilityState*> bound_elements;
	AccessibilityNodeId next_node_id = 1;
	mutable std::mutex snapshot_mutex;
	std::vector<NodeSnapshot> node_snapshot;
	std::vector<NodeSnapshot> pending_node_update;
	std::vector<AccessibilityNodeId> removed_node_ids;
	std::vector<TrackedTextElement> tracked_text_elements;
	std::mutex pending_action_mutex;
	std::vector<PendingAction> pending_actions;
	AccessibilityWakeCallback wake_callback = nullptr;
	void* wake_callback_userdata = nullptr;
	accesskit_unix_adapter* accesskit_adapter = nullptr;
	AccessibilityNodeId focused_node_id = 0;
	bool window_focused = false;
};

} // namespace Rml
