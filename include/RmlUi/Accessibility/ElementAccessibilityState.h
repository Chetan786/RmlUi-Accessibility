#pragma once

#include <cstdint>
#include <vector>
#include <utility>

#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/EventListener.h>

namespace Rml {

class AccessibilityBridge;
class DocumentAccessibilityState;
class Element;
class ElementFormControlInput;
class ElementFormControlTextArea;
struct AccessibilityRelation;
enum class AccessibilityRelationType;
enum class AccessibilityPresentationMode;
namespace Detail {
class ContextAccessibilityState;
struct NodeSnapshot;
}

using AccessibilityNodeId = std::uint64_t;

/// Independently coalesced aspects of an element's accessible representation.
enum class AccessibilityDirtyFlag : std::uint8_t {
	None = 0,
	Semantics = 1 << 0,
	Geometry = 1 << 1,
	Children = 1 << 2,
	Subtree = 1 << 3,
	Presentation = 1 << 4,
};

constexpr AccessibilityDirtyFlag operator|(AccessibilityDirtyFlag lhs, AccessibilityDirtyFlag rhs)
{
	return AccessibilityDirtyFlag(std::uint8_t(lhs) | std::uint8_t(rhs));
}

constexpr AccessibilityDirtyFlag& operator|=(AccessibilityDirtyFlag& lhs, AccessibilityDirtyFlag rhs)
{
	lhs = lhs | rhs;
	return lhs;
}

constexpr bool HasAnyAccessibilityDirtyFlag(AccessibilityDirtyFlag value, AccessibilityDirtyFlag flags)
{
	return (std::uint8_t(value) & std::uint8_t(flags)) != 0;
}

/// Element-owned accessibility identity, invalidation, and text-selection state.
///
/// This is support machinery for AccessibleElementSupport and the bridge, not
/// an independently owned sidecar. Its lifetime must exactly match its Element.
class ElementAccessibilityState : private EventListener {
public:
	explicit ElementAccessibilityState(Element& owner_element);
	~ElementAccessibilityState();

	ElementAccessibilityState(const ElementAccessibilityState&) = delete;
	ElementAccessibilityState& operator=(const ElementAccessibilityState&) = delete;

	AccessibilityNodeId GetNodeId() const { return node_id; }
	const std::vector<AccessibilityNodeId>& GetTextRunNodeIds() const { return text_run_node_ids; }
	AccessibilityNodeId GetDocumentTextRunNodeId() const { return document_text_run_node_id; }
	AccessibilityBridge* GetBridge() const { return bridge; }
	const String& GetDefaultRole() const { return default_role; }
	void SetDefaultRole(String role) { default_role = std::move(role); }
	String GetRole() const;
	String GetName() const;
	String GetDescription() const;
	String GetText(bool include_hidden = false) const;

	bool HasTextSelection() const { return text_selection_initialised; }
	int GetTextSelectionAnchor() const { return text_selection_anchor; }
	int GetTextSelectionFocus() const { return text_selection_focus; }
	void SetNativeTextSelection(int anchor, int focus)
	{
		text_selection_anchor = anchor;
		text_selection_focus = focus;
		text_selection_initialised = true;
		text_selection_override = false;
	}
	void SetTextSelectionOverride(int anchor, int focus, int native_anchor, int native_focus)
	{
		text_selection_anchor = anchor;
		text_selection_focus = focus;
		text_selection_initialised = true;
		text_selection_override = true;
		selection_override_native_anchor = native_anchor;
		selection_override_native_focus = native_focus;
	}
	bool ReapplyTextSelectionOverride(int native_anchor, int native_focus)
	{
		if (!text_selection_override)
			return false;
		if (native_anchor == text_selection_anchor && native_focus == text_selection_focus)
		{
			text_selection_override = false;
			return false;
		}
		if (native_anchor == selection_override_native_anchor && native_focus == selection_override_native_focus)
			return true;
		SetNativeTextSelection(native_anchor, native_focus);
		return false;
	}

	void MarkDirty(AccessibilityDirtyFlag flags);
	void InvalidateRadioGroupMembership();
	void OnChildAdd(Element* child);
	void OnChildRemove(Element* child);

private:
	friend class AccessibilityBridge;
	friend class AccessibleElementDocument;
	friend class DocumentAccessibilityState;
	friend class Detail::ContextAccessibilityState;

	void RegisterWithOwnerDocument();
	void Bind(AccessibilityBridge& owner_bridge);
	void Unbind();
	void RemoveFromDirtyQueue();
	bool IsInVisibleDocument() const;
	bool IsIncludedInAccessibilityTree() const;
	bool GetBounds(Rectanglef& bounds) const;
	bool UpdateSnapshots(std::vector<AccessibilityNodeId>& changed_node_ids);
	Detail::NodeSnapshot BuildNodeSnapshot();
	Detail::NodeSnapshot BuildDocumentTextRunSnapshot(AccessibilityNodeId text_run_node_id) const;
	Detail::NodeSnapshot BuildTextRunSnapshot(
		ElementFormControlInput& input, AccessibilityNodeId text_run_node_id) const;
	std::vector<Detail::NodeSnapshot> BuildTextRunSnapshots(
		ElementFormControlTextArea& text_area, const std::vector<AccessibilityNodeId>& node_ids) const;
	void AddRadioGroupMetadata(ElementFormControlInput& input, Detail::NodeSnapshot& node) const;
	void AppendSnapshotChildren(Element& element, std::vector<AccessibilityNodeId>& children) const;
	void AppendDocumentTextRunChildren(Element& element, std::vector<AccessibilityNodeId>& children);
	static String GetRole(const Element& element);
	static AccessibilityPresentationMode GetPresentationMode(const Element& element);
	static String GetName(const Element& element);
	static String GetDescription(const Element& element);
	static String GetRelationText(const Element& element, AccessibilityRelationType type, bool& has_relation);
	static String GetText(const Element& element, bool include_hidden = false);
	static void AppendText(
		const Element& element, const Element* name_root, String& text, bool include_hidden);
	static bool IsInVisibleDocument(const Element& element);
	static bool IsIncludedInAccessibilityTree(const Element& element);
	static Element* FindAccessibleAncestor(Element* element);
	static ElementAccessibilityState* Find(Element& element);
	static const ElementAccessibilityState* Find(const Element& element);
	static ElementAccessibilityState* Discover(Element& element);
	void ProcessEvent(Event& event) override;

	struct DirtyLink {
		// Pointer-to-pointer linkage permits constant-time removal without a
		// special case for the context dirty-list head. A null previous_next
		// means the element is not currently queued.
		ElementAccessibilityState** previous_next = nullptr;
		ElementAccessibilityState* next = nullptr;
	};

	Element& owner_element;
	DocumentAccessibilityState* registered_document = nullptr;
	AccessibilityBridge* bridge = nullptr;
	AccessibilityNodeId node_id = 0;
	String default_role;
	std::vector<AccessibilityNodeId> text_run_node_ids;
	AccessibilityNodeId document_text_run_node_id = 0;
	AccessibilityDirtyFlag dirty_flags = AccessibilityDirtyFlag::None;
	// Canonical selection exposed to AccessKit. This may briefly differ from
	// RmlUi's native selection while an accessibility action is being applied.
	bool text_selection_initialised = false;
	int text_selection_anchor = 0;
	int text_selection_focus = 0;
	// When an action changes selection, retain the native pre-action value so a
	// following RmlUi update can be recognised as stale and safely re-applied.
	bool text_selection_override = false;
	int selection_override_native_anchor = 0;
	int selection_override_native_focus = 0;
	DirtyLink dirty_link;
	AccessibilityRelation* relations_head = nullptr;
	AccessibilityRelation** relations_tail_next = &relations_head;
};

} // namespace Rml
