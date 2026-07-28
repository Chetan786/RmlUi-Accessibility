#pragma once

#include "AccessibleElement.h"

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

enum class AccessibilityPresentationMode { Application, Document };

class ElementText;
class ElementFormControlInput;
class ElementFormControlTextArea;

enum class AccessibilityRelationType { LabelledBy, DescribedBy, Label, Controls, Owns };

struct AccessibilityRelation;

struct AccessibilityRelationLink {
	AccessibilityRelation** previous_next = nullptr;
	AccessibilityRelation* next = nullptr;
};

struct AccessibilityRelationSource {
	explicit AccessibilityRelationSource(Element& source_element);

	ObserverPtr<Element> element;
	AccessibilityRelation* dependents_head = nullptr;
	std::uint64_t propagation_generation = 0;
};

struct AccessibilityRelation {
	AccessibilityRelation(AccessibilityRelationType relation_type, AccessibilityRelationSource* relation_source,
		ElementAccessibilityState* relation_target, std::size_t relation_slot_index) :
		type(relation_type), source(relation_source), target(relation_target), slot_index(relation_slot_index)
	{}

	AccessibilityRelation(const AccessibilityRelation&) = delete;
	AccessibilityRelation& operator=(const AccessibilityRelation&) = delete;
	AccessibilityRelation(AccessibilityRelation&&) = delete;
	AccessibilityRelation& operator=(AccessibilityRelation&&) = delete;

	AccessibilityRelationType type;
	AccessibilityRelationSource* source = nullptr;
	ElementAccessibilityState* target = nullptr;
	AccessibilityRelationLink source_link;
	AccessibilityRelationLink target_link;
	std::size_t slot_index = 0;
};

using AccessibilityRelationSlot = std::variant<std::size_t, AccessibilityRelation>;

enum class AccessibilityAnnouncementPriority { Polite, Assertive };

/// Called from an AccessKit worker thread when pending actions need main-thread processing.
using AccessibilityWakeCallback = void (*)(void* userdata);

class AccessibilityBridge : public Plugin {
public:
	explicit AccessibilityBridge(AccessibilityWakeCallback wake_callback = nullptr, void* wake_callback_userdata = nullptr);
	~AccessibilityBridge() override;

	AccessibilityBridge(const AccessibilityBridge&) = delete;
	AccessibilityBridge& operator=(const AccessibilityBridge&) = delete;

	void AttachDocument(ElementDocument& document);
	/// Register an accessibility-aware element instancer for an exact RmlUI tag.
	/// The bridge retains the instancer for RmlUI's required lifetime.
	void RegisterElementInstancer(const String& tag, ElementInstancer& instancer);
	/// Register the prototype's complete set of opt-in HTML-like semantic tags.
	/// Applications may call this convenience method or register only the tags they use.
	void RegisterStandardElementSemantics();
	template <typename ElementType>
	void RegisterElement(const String& tag)
	{
		auto instancer = std::make_unique<ElementInstancerGeneric<ElementType>>();
		RegisterElementInstancer(tag, *instancer);
		custom_element_instancers.push_back(std::move(instancer));
	}
	/// Set a runtime presentation-mode override for the attached document.
	void SetPresentationMode(AccessibilityPresentationMode mode);
	/// Clear the runtime override and use the document's data-a11y-presentation attribute.
	void ClearPresentationModeOverride();
	[[nodiscard]] AccessibilityPresentationMode GetPresentationMode() const;
	void SetWindowFocus(bool is_focused);
	/// Returns true while the platform accessibility adapter is active for this application.
	[[nodiscard]] bool IsActive() const { return accesskit_active.load(); }
	/// Submit speech through an active AccessKit adapter without requiring a document node.
	/// Must be called on the RmlUi thread. The message is copied by AccessKit before this function returns.
	/// Returns false when no assistive technology is active.
	[[nodiscard]] bool Announce(StringView message,
		AccessibilityAnnouncementPriority priority = AccessibilityAnnouncementPriority::Polite);
	/// Execute and remove all pending AccessKit actions. Must be called on the RmlUi thread.
	// Drain actions queued by AccessKit. Call this on the host's UI thread after
	// normal RmlUi input/update processing and before Update() publishes a tree.
	bool ProcessPendingActions();
	void Update();

	int GetEventClasses() override;
	void OnDocumentUnload(ElementDocument* unloaded_document) override;
	void OnElementDestroy(Element* destroyed_element) override;
	void OnShutdown() override;

private:
	friend class ElementAccessibilityState;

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

	struct TrackedTextElement {
		ObserverPtr<Element> element;
		String text;
	};

	struct DirectAnnouncement {
		AccessibilityNodeId node_id = 0;
		StringView message;
		AccessibilityAnnouncementPriority priority = AccessibilityAnnouncementPriority::Polite;
	};

	void BindSubtree(Element& element);
	void UnbindSubtree(Element& element);
	void DetachDocument();
	void BindElement(ElementAccessibilityState& state);
	void UnbindElement(ElementAccessibilityState& state);
	void QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags);
	void RemoveDirtyElement(ElementAccessibilityState& state);
	void RebuildAccessibilityRelations();
	void ResolveAccessibilityRelations(ElementAccessibilityState& target);
	void ResolveNativeLabelRelations(Element& element);
	Element* FindNativeLabelTarget(Element& label) const;
	void CreateAccessibilityRelation(
		AccessibilityRelationType type, Element& source, ElementAccessibilityState& target);
	void DestroyAccessibilityRelation(AccessibilityRelation& relation);
	void DestroyAccessibilityRelations(ElementAccessibilityState& target);
	void RemoveAccessibilityRelationSource(Element* source_element, bool invalidate_dependents);
	void ClearAccessibilityRelations();
	void InvalidateAccessibilityDependents(Element& changed_element, bool include_descendant_sources);
	void InvalidateAccessibilityRelationSource(AccessibilityRelationSource& source);

	void TrackTextElement(ElementText& element);
	void UntrackTextElement(ElementText& element);
	void CollectChangedTextElements(std::vector<Element*>& affected_elements);
	bool IsElementInVisibleDocument(const Element& element) const;
	bool IsElementIncludedInAccessibilityTree(const Element& element) const;
	Element* FindAccessibleAncestor(Element* element) const;
	void AddAffectedElement(std::vector<Element*>& affected_elements, Element* element) const;
	void ReconcileAccessibleSubtree(Element& element, std::vector<Element*>& affected_elements,
		std::vector<AccessibilityNodeId>& inaccessible_node_ids) const;
	bool GetElementBounds(Element& element, Rectanglef& bounds) const;
	bool CollectChangedGeometry(std::vector<AccessibilityNodeId>& changed_node_ids);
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
	String GetAccessibleName(const Element& element) const;
	String GetAccessibleDescription(const Element& element) const;
	String GetAccessibilityRelationText(const Element& element, AccessibilityRelationType type, bool& has_relation) const;
	String GetAccessibleText(const Element& element, bool include_hidden = false) const;
	void AppendAccessibleText(const Element& element, const Element* name_root, String& text, bool include_hidden) const;
	void LogUpdate(const std::vector<AccessibilityNodeId>& changed_node_ids) const;
	Element* FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const;
	AccessibilityNodeId GetFocusedNodeId() const;
	bool UpdateFocusedNodeId();
	void InitialiseAccessKit();
	void RestoreRegisteredElementInstancers();
	void PublishAccessKitUpdate();
	accesskit_node* BuildAccessKitNode(const NodeSnapshot& snapshot_node) const;
	accesskit_node* BuildAccessKitWindowNode(
		AccessibilityNodeId document_node_id, AccessibilityNodeId announcement_node_id) const;
	accesskit_node* BuildAccessKitAnnouncementNode(const DirectAnnouncement& announcement) const;
	accesskit_tree_update* BuildAccessKitInitialTree();
	accesskit_tree_update* BuildAccessKitUpdate();
	static accesskit_tree_update* HandleAccessKitActivation(void* userdata);
	static accesskit_tree_update* HandleAccessKitUpdate(void* userdata);
	static void HandleAccessKitAction(accesskit_action_request* request, void* userdata);
	static void HandleAccessKitDeactivation(void* userdata);

	std::unique_ptr<ElementInstancer> element_instancer;
	std::unique_ptr<ElementInstancer> document_instancer;
	std::unique_ptr<ElementInstancer> input_instancer;
	std::unique_ptr<ElementInstancer> select_instancer;
	std::unique_ptr<ElementInstancer> text_area_instancer;
	std::unique_ptr<ElementInstancer> image_instancer;
	std::unique_ptr<ElementInstancer> progress_instancer;
	std::unique_ptr<ElementInstancer> tab_set_instancer;
	struct RegisteredElementInstancer {
		String tag;
		ElementInstancer* previous = nullptr;
	};
	std::vector<std::unique_ptr<ElementInstancer>> custom_element_instancers;
	std::vector<RegisteredElementInstancer> registered_element_instancers;
	bool registered_element_instancers_restored = false;
	ObserverPtr<Element> document;
	String observed_document_title;
	ElementAccessibilityState* dirty_head = nullptr;
	std::vector<ElementAccessibilityState*> bound_elements;
	std::deque<AccessibilityRelationSlot> relation_slots;
	std::unordered_map<Element*, AccessibilityRelationSource> relation_sources;
	std::size_t first_free_relation_slot = std::numeric_limits<std::size_t>::max();
	std::uint64_t relation_propagation_generation = 0;
	bool accessibility_relations_dirty = false;
	bool radio_groups_dirty = false;
	AccessibilityNodeId next_node_id = 1;
	mutable std::mutex snapshot_mutex;
	std::vector<NodeSnapshot> node_snapshot;
	std::vector<AccessibilityNodeId> pending_node_update_ids;
	std::optional<DirectAnnouncement> pending_direct_announcement;
	std::optional<AccessibilityPresentationMode> presentation_mode_override;
	std::optional<AccessibilityPresentationMode> observed_presentation_mode;
	AccessibilityNodeId published_document_node_id = 0;
	AccessibilityNodeId published_direct_announcement_node_id = 0;
	bool direct_announcement_update_built = false;
	std::vector<AccessibilityNodeId> removed_node_ids;
	std::vector<TrackedTextElement> tracked_text_elements;
	std::mutex pending_action_mutex;
	std::vector<PendingAction> pending_actions;
	AccessibilityWakeCallback wake_callback = nullptr;
	void* wake_callback_userdata = nullptr;
	accesskit_unix_adapter* accesskit_adapter = nullptr;
	std::atomic_bool accesskit_active = false;
	AccessibilityNodeId focused_node_id = 0;
	bool window_focused = false;
};

} // namespace Rml
