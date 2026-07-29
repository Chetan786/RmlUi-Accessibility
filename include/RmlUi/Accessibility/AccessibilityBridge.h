#pragma once

#include "AccessibleElement.h"
#include "DocumentAccessibilityState.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/ObserverPtr.h>
#include <RmlUi/Core/Plugin.h>
#include <RmlUi/Core/StringUtilities.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <atomic>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <variant>
#include <vector>

struct accesskit_action_request;
struct accesskit_node;
struct accesskit_tree_update;
struct accesskit_unix_adapter;

namespace Rml {

class ElementText;
class ElementFormControlInput;
class ElementFormControlTextArea;

enum class AccessibilityAnnouncementPriority { Polite, Assertive };

/// Called from an AccessKit worker thread when pending actions need main-thread processing.
/// The callback must be thread-safe and must only wake the host event loop; it must not call RmlUi.
using AccessibilityWakeCallback = void (*)(void* userdata);

class AccessibilityBridge : public Plugin {
public:
	/// Construct and register the accessibility plugin.
	/// Create the bridge after RmlUi initialization and before loading documents. Keep it alive
	/// through RmlUi shutdown so plugin lifecycle notifications can detach all accessible state.
	explicit AccessibilityBridge(AccessibilityWakeCallback wake_callback = nullptr, void* wake_callback_userdata = nullptr);
	~AccessibilityBridge() override;

	AccessibilityBridge(const AccessibilityBridge&) = delete;
	AccessibilityBridge& operator=(const AccessibilityBridge&) = delete;

	/// Register an accessibility-aware element instancer for an exact RmlUI tag.
	/// The bridge retains the instancer for RmlUI's required lifetime.
	void RegisterElementInstancer(const String& tag, ElementInstancer& instancer);
	/// Register the complete set of opt-in HTML-like semantic tags.
	/// Applications may call this convenience method or register only the tags they use.
	void RegisterStandardElementSemantics();
	template <typename ElementType>
	void RegisterElement(const String& tag)
	{
		auto instancer = std::make_unique<ElementInstancerGeneric<ElementType>>();
		RegisterElementInstancer(tag, *instancer);
		owned_element_instancers.push_back(std::move(instancer));
	}
	/// Forward the native host window's current keyboard-focus state to AccessKit.
	void SetWindowFocus(bool is_focused);
	/// Returns true while the platform accessibility adapter is active for this application.
	[[nodiscard]] bool IsActive() const { return accesskit_active.load(); }
	/// Submit speech through an active AccessKit adapter without requiring a document node.
	/// Must be called on the RmlUi thread. The message is copied by AccessKit before this function returns.
	/// Returns false when no assistive technology is active.
	[[nodiscard]] bool Announce(StringView message,
		AccessibilityAnnouncementPriority priority = AccessibilityAnnouncementPriority::Polite);
	/// Execute and remove all pending AccessKit actions on the RmlUi thread.
	/// Call after native input and Context::Update(). If this returns true, update the context
	/// once more before calling Update() so action-driven mutations are published immediately.
	bool ProcessPendingActions();
	/// Reconcile dirty RmlUi state and publish incremental AccessKit updates.
	/// Must be called on the RmlUi thread after all context updates for the frame.
	void Update();

	int GetEventClasses() override;
	void OnDocumentLoad(ElementDocument* loaded_document) override;
	void OnDocumentUnload(ElementDocument* unloaded_document) override;
	void OnElementDestroy(Element* destroyed_element) override;
	void OnShutdown() override;

private:
	friend class ElementAccessibilityState;
	friend class AccessibleElementDocument;

	enum class InvalidState : std::uint8_t { True, Grammar, Spelling };
	enum class AriaCurrent : std::uint8_t { True, Page, Step, Location, Date, Time };
	enum class PopupType : std::uint8_t { Menu, Listbox, Tree, Grid, Dialog };
	enum class LivePoliteness : std::uint8_t { Off, Polite, Assertive };

	struct NumericValueData {
		double value = 0;
		double minimum = 0;
		double maximum = 0;
		double step = 0;
		bool operator==(const NumericValueData&) const = default;
	};

	struct TextSelectionData {
		AccessibilityNodeId anchor_node_id = 0;
		AccessibilityNodeId focus_node_id = 0;
		std::size_t anchor_offset = 0;
		std::size_t focus_offset = 0;
		bool operator==(const TextSelectionData&) const = default;
	};

	struct RelationMetadata {
		std::vector<AccessibilityNodeId> labelled_by;
		std::vector<AccessibilityNodeId> described_by;
		std::vector<AccessibilityNodeId> controls;
		std::vector<AccessibilityNodeId> owns;
	};

	struct TableMetadata {
		bool has_row_index : 1 = false;
		bool has_column_index : 1 = false;
		std::size_t row_index = 0;
		std::size_t column_index = 0;
		std::size_t row_count = 0;
		std::size_t column_count = 0;
	};

	struct NodeSnapshot {
		using RoleData = std::variant<std::monostate, NumericValueData, TextSelectionData>;

		NumericValueData& EnsureNumericData()
		{
			if (!std::holds_alternative<NumericValueData>(role_data))
				return role_data.emplace<NumericValueData>();
			return std::get<NumericValueData>(role_data);
		}
		TextSelectionData& EnsureTextSelectionData()
		{
			if (!std::holds_alternative<TextSelectionData>(role_data))
				return role_data.emplace<TextSelectionData>();
			return std::get<TextSelectionData>(role_data);
		}
		const NumericValueData& GetNumericData() const { return std::get<NumericValueData>(role_data); }
		const TextSelectionData& GetTextSelectionData() const { return std::get<TextSelectionData>(role_data); }

		AccessibilityNodeId id = 0;
		String role;
		String name;
		String description;
		String value;
		String placeholder;
		std::size_t level = 0;
		Rectanglef bounds;
		RoleData role_data;
		bool has_bounds : 1 = false;
		bool has_numeric_value : 1 = false;
		bool is_vertical : 1 = false;
		bool is_checked : 1 = false;
		bool is_disabled : 1 = false;
		bool has_required : 1 = false;
		bool is_required : 1 = false;
		bool has_read_only : 1 = false;
		bool is_read_only : 1 = false;
		bool has_invalid : 1 = false;
		InvalidState invalid_state = InvalidState::True;
		bool has_current : 1 = false;
		AriaCurrent current_state = AriaCurrent::True;
		bool has_popup : 1 = false;
		PopupType popup_type = PopupType::Menu;
		bool is_busy : 1 = false;
		bool is_modal : 1 = false;
		bool has_expanded : 1 = false;
		bool is_expanded : 1 = false;
		bool is_selected : 1 = false;
		bool has_url : 1 = false;
		String url;
		AccessibilityNodeId active_descendant = 0;
		RelationMetadata relations;
		bool has_live : 1 = false;
		LivePoliteness live = LivePoliteness::Off;
		bool is_live_atomic : 1 = false;
		bool has_text_selection : 1 = false;
		std::vector<AccessibilityNodeId> text_run_node_ids;
		std::size_t position_in_set = 0;
		std::size_t size_of_set = 0;
		TableMetadata table;
		std::vector<std::uint8_t> character_lengths;
		std::vector<AccessibilityNodeId> radio_group;
		std::vector<AccessibilityNodeId> children;

		bool IsEquivalentTo(const NodeSnapshot& other) const;
	};

	enum class PendingActionType {
		Focus,
		Click,
		Expand,
		Collapse,
		Decrement,
		Increment,
		SetValue,
		ReplaceSelectedText,
		SetTextSelection,
	};

	struct PendingAction {
		AccessibilityNodeId target = 0;
		PendingActionType type = PendingActionType::Focus;
		double numeric_value = 0;
		String text;
		AccessibilityNodeId selection_anchor_node = 0;
		AccessibilityNodeId selection_focus_node = 0;
		std::size_t selection_anchor = 0;
		std::size_t selection_focus = 0;
	};

	struct DirectAnnouncement {
		AccessibilityNodeId node_id = 0;
		StringView message;
		AccessibilityAnnouncementPriority priority = AccessibilityAnnouncementPriority::Polite;
	};

	void BindSubtree(Element& element);
	void UnbindSubtree(Element& element);
	void AddDocument(ElementDocument& document);
	void RemoveDocument(ElementDocument& document);
	void DetachDocument(AccessibleElementDocument& document);
	ElementAccessibilityState* GetElementAccessibilityState(Element* element) const;
	const ElementAccessibilityState* GetElementAccessibilityState(const Element* element) const;
	DocumentAccessibilityState* GetDocumentAccessibilityState(const Element& element) const;
	void BindElement(ElementAccessibilityState& state);
	void UnbindElement(ElementAccessibilityState& state);
	void QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags);
	void InvalidateRadioGroups(Element& element);
	void RemoveDirtyElement(ElementAccessibilityState& state);
	void ResolveAccessibilityRelations(ElementAccessibilityState& target);
	void ResolveNativeLabelRelations(Element& element);
	Element* FindNativeLabelTarget(Element& label) const;
	void CreateAccessibilityRelation(
		AccessibilityRelationType type, Element& source, ElementAccessibilityState& target);
	void DestroyAccessibilityRelation(AccessibilityRelation& relation);
	void DestroyAccessibilityRelations(ElementAccessibilityState& target);
	void RemoveAccessibilityRelationSource(Element* source_element, bool invalidate_dependents);
	void InvalidateAccessibilityDependents(Element& changed_element, bool include_descendant_sources);
	void InvalidateAccessibilityRelationSource(AccessibilityRelationSource& source);

	void TrackTextElement(ElementText& element);
	void UntrackTextElement(ElementText& element);
	bool IsElementInVisibleDocument(const Element& element) const;
	bool IsElementIncludedInAccessibilityTree(const Element& element) const;
	Element* FindAccessibleAncestor(Element* element) const;
	void AddAffectedElement(std::vector<Element*>& affected_elements, Element* element) const;
	void ReconcileAccessibleSubtree(Element& element, std::vector<Element*>& affected_elements,
		std::vector<AccessibilityNodeId>& inaccessible_node_ids) const;
	bool GetElementBounds(Element& element, Rectanglef& bounds) const;
	NodeSnapshot* FindNodeSnapshot(AccessibilityNodeId node_id);
	const NodeSnapshot* FindNodeSnapshot(AccessibilityNodeId node_id) const;
	bool UpdateElementSnapshots(Element& element, std::vector<AccessibilityNodeId>& changed_node_ids);
	NodeSnapshot BuildNodeSnapshot(Element& element);
	void AddRadioGroupMetadata(ElementFormControlInput& input, NodeSnapshot& node) const;
	NodeSnapshot BuildDocumentTextRunSnapshot(Element& element, AccessibilityNodeId node_id) const;
	NodeSnapshot BuildTextRunSnapshot(ElementFormControlInput& input, AccessibilityNodeId node_id) const;
	std::vector<NodeSnapshot> BuildTextRunSnapshots(
		ElementFormControlTextArea& text_area, const std::vector<AccessibilityNodeId>& node_ids) const;
	void AppendSnapshotChildren(Element& element, std::vector<AccessibilityNodeId>& children) const;
	void AppendDocumentTextRunChildren(Element& element, std::vector<AccessibilityNodeId>& children);
	bool UpdateNodeSnapshot(NodeSnapshot node, std::vector<AccessibilityNodeId>& changed_node_ids);
	bool RemoveNodeSnapshot(AccessibilityNodeId node_id);
	String GetAccessibilityRole(const Element& element) const;
	AccessibilityPresentationMode GetPresentationMode(const Element& element) const;
	String GetAccessibleName(const Element& element) const;
	String GetAccessibleDescription(const Element& element) const;
	String GetAccessibilityRelationText(const Element& element, AccessibilityRelationType type, bool& has_relation) const;
	String GetAccessibleText(const Element& element, bool include_hidden = false) const;
	void AppendAccessibleText(const Element& element, const Element* name_root, String& text, bool include_hidden) const;
	void LogUpdate(const std::vector<AccessibilityNodeId>& changed_node_ids) const;
	Element* FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const;
	AccessibilityNodeId GetFocusedNodeId() const;
	bool UpdateFocusedNodeId();
	std::vector<AccessibilityNodeId> CollectVisibleDocumentNodeIds() const;
	void InitialiseAccessKit();
	void RestoreRegisteredElementInstancers();
	void PublishAccessKitUpdate();
	accesskit_node* BuildAccessKitNode(const NodeSnapshot& snapshot_node) const;
	accesskit_node* BuildAccessKitWindowNode(
		const std::vector<AccessibilityNodeId>& child_document_node_ids, AccessibilityNodeId announcement_node_id) const;
	accesskit_node* BuildAccessKitAnnouncementNode(const DirectAnnouncement& announcement) const;
	accesskit_tree_update* BuildAccessKitInitialTree();
	accesskit_tree_update* BuildAccessKitUpdate();
	static accesskit_tree_update* HandleAccessKitActivation(void* userdata);
	static accesskit_tree_update* HandleAccessKitUpdate(void* userdata);
	static void HandleAccessKitAction(accesskit_action_request* request, void* userdata);
	static void HandleAccessKitDeactivation(void* userdata);

	struct RegisteredElementInstancer {
		String tag;
		ElementInstancer* previous = nullptr;
	};
	std::vector<std::unique_ptr<ElementInstancer>> owned_element_instancers;
	std::vector<RegisteredElementInstancer> element_instancer_registrations;
	bool element_instancers_restored = false;

	// RmlUi lifecycle and global invalidation state.
	std::vector<ObserverPtr<Element>> documents;
	ElementAccessibilityState* dirty_head = nullptr;
	AccessibilityNodeId next_node_id = 1;

	// Canonical state for the single AccessKit application tree.
	mutable std::mutex snapshot_mutex;
	std::vector<NodeSnapshot> node_snapshots;
	std::vector<AccessibilityNodeId> pending_node_update_ids;
	std::vector<AccessibilityNodeId> removed_node_ids;
	std::vector<AccessibilityNodeId> document_node_ids;
	std::optional<DirectAnnouncement> pending_direct_announcement;
	std::vector<AccessibilityNodeId> published_document_node_ids;
	AccessibilityNodeId published_direct_announcement_node_id = 0;
	AccessibilityNodeId focused_node_id = 0;
	bool direct_announcement_update_built = false;

	// Worker-thread actions awaiting delivery on the RmlUi thread.
	std::mutex pending_action_mutex;
	std::vector<PendingAction> pending_actions;

	// Host and platform adapter state.
	AccessibilityWakeCallback wake_callback = nullptr;
	void* wake_callback_userdata = nullptr;
	accesskit_unix_adapter* accesskit_adapter = nullptr;
	std::atomic_bool accesskit_active = false;
	bool window_focused = false;
};

} // namespace Rml
