#pragma once

#include "AccessibleElement.h"
#include "AccessibilityContext.h"
#include "Detail/ContextAccessibilityState.h"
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

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

struct accesskit_action_request;
struct accesskit_node;
struct accesskit_tree_update;
struct accesskit_unix_adapter;

namespace Rml {

class Context;
class ElementText;
class ElementFormControlInput;
class ElementFormControlTextArea;

/// Called from an AccessKit worker thread when pending actions need main-thread processing.
/// The callback must be thread-safe and must only wake the host event loop; it must not call RmlUi
/// or dereference the accessibility context from the worker thread. It must not throw exceptions.
using AccessibilityWakeCallback = std::function<void(AccessibilityContext*)>;

class AccessibilityBridge : public Plugin {
public:
	/// Construct and register the accessibility plugin.
	/// Create the bridge after RmlUi initialization and before creating contexts. Keep it alive
	/// through RmlUi shutdown so plugin lifecycle notifications can detach all accessible state.
	explicit AccessibilityBridge(AccessibilityWakeCallback wake_callback = {});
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
	/// Find the bridge-owned accessibility interface for a tracked RmlUi context.
	/// The returned pointer remains valid until the context or bridge is destroyed.
	[[nodiscard]] AccessibilityContext* GetAccessibilityContext(Context& context);
	[[nodiscard]] const AccessibilityContext* GetAccessibilityContext(const Context& context) const;
	/// Returns true while any context's platform accessibility adapter is active.
	[[nodiscard]] bool IsActive() const;

	int GetEventClasses() override;
	void OnContextCreate(Context* context) override;
	void OnContextDestroy(Context* context) override;
	void OnDocumentLoad(ElementDocument* loaded_document) override;
	void OnDocumentUnload(ElementDocument* unloaded_document) override;
	void OnElementDestroy(Element* destroyed_element) override;
	void OnShutdown() override;

private:
	friend class AccessibilityContext;
	friend class Detail::ContextAccessibilityState;
	friend class ElementAccessibilityState;
	friend class AccessibleElementDocument;

	using InvalidState = Detail::InvalidState;
	using AriaCurrent = Detail::AriaCurrent;
	using PopupType = Detail::PopupType;
	using LivePoliteness = Detail::LivePoliteness;
	using NodeSnapshot = Detail::NodeSnapshot;
	using PendingAction = Detail::PendingAction;
	using PendingActionType = Detail::PendingActionType;
	using DirectAnnouncement = Detail::DirectAnnouncement;
	using ContextState = Detail::ContextAccessibilityState;

	ContextState* GetContextState(Context& context);
	const ContextState* GetContextState(const Context& context) const;
	ContextState* GetContextState(const Element& element) const;
	void SetWindowFocus(ContextState& context_state, bool focused);
	bool Announce(ContextState& context_state, StringView message, AccessibilityAnnouncementPriority priority);
	bool ProcessPendingActions(ContextState& context_state);
	void Update(ContextState& context_state);
	void BindSubtree(Element& element);
	void UnbindSubtree(Element& element);
	void AddDocument(ElementDocument& document);
	void RemoveDocument(ElementDocument& document);
	void DetachDocument(AccessibleElementDocument& document);
	void DetachAllContexts();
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
	NodeSnapshot* FindNodeSnapshot(ContextState& context_state, AccessibilityNodeId node_id);
	const NodeSnapshot* FindNodeSnapshot(const ContextState& context_state, AccessibilityNodeId node_id) const;
	bool UpdateElementSnapshots(Element& element, std::vector<AccessibilityNodeId>& changed_node_ids);
	NodeSnapshot BuildNodeSnapshot(Element& element);
	void AddRadioGroupMetadata(ElementFormControlInput& input, NodeSnapshot& node) const;
	NodeSnapshot BuildDocumentTextRunSnapshot(Element& element, AccessibilityNodeId node_id) const;
	NodeSnapshot BuildTextRunSnapshot(ElementFormControlInput& input, AccessibilityNodeId node_id) const;
	std::vector<NodeSnapshot> BuildTextRunSnapshots(
		ElementFormControlTextArea& text_area, const std::vector<AccessibilityNodeId>& node_ids) const;
	void AppendSnapshotChildren(Element& element, std::vector<AccessibilityNodeId>& children) const;
	void AppendDocumentTextRunChildren(Element& element, std::vector<AccessibilityNodeId>& children);
	bool UpdateNodeSnapshot(ContextState& context_state, NodeSnapshot node, std::vector<AccessibilityNodeId>& changed_node_ids);
	bool RemoveNodeSnapshot(ContextState& context_state, AccessibilityNodeId node_id);
	String GetAccessibilityRole(const Element& element) const;
	AccessibilityPresentationMode GetPresentationMode(const Element& element) const;
	String GetAccessibleName(const Element& element) const;
	String GetAccessibleDescription(const Element& element) const;
	String GetAccessibilityRelationText(const Element& element, AccessibilityRelationType type, bool& has_relation) const;
	String GetAccessibleText(const Element& element, bool include_hidden = false) const;
	void AppendAccessibleText(const Element& element, const Element* name_root, String& text, bool include_hidden) const;
	void LogUpdate(const ContextState& context_state, const std::vector<AccessibilityNodeId>& changed_node_ids) const;
	Element* FindElementByNodeId(Element& element, AccessibilityNodeId node_id) const;
	AccessibilityNodeId GetFocusedNodeId(const ContextState& context_state) const;
	bool UpdateFocusedNodeId(ContextState& context_state);
	std::vector<AccessibilityNodeId> CollectVisibleDocumentNodeIds(const ContextState& context_state) const;
	void InitialiseAccessKit(ContextState& context_state);
	void RestoreRegisteredElementInstancers();
	void PublishAccessKitUpdate(ContextState& context_state);
	accesskit_node* BuildAccessKitNode(const NodeSnapshot& snapshot_node) const;
	accesskit_node* BuildAccessKitWindowNode(
		const std::vector<AccessibilityNodeId>& child_document_node_ids, AccessibilityNodeId announcement_node_id) const;
	accesskit_node* BuildAccessKitAnnouncementNode(const DirectAnnouncement& announcement) const;
	accesskit_tree_update* BuildAccessKitInitialTree(ContextState& context_state);
	accesskit_tree_update* BuildAccessKitUpdate(ContextState& context_state);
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

	// RmlUi lifecycle and globally unique identity state.
	std::unordered_map<Context*, ContextState> context_states;
	AccessibilityNodeId next_node_id = 1;

	// Host and platform adapter state.
	AccessibilityWakeCallback wake_callback;
};

} // namespace Rml
