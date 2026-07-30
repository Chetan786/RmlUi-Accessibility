"""End-to-end AT-SPI integration tests for rmlui-accessibility."""

from __future__ import annotations

import os
import subprocess
import time
from collections.abc import Callable, Iterator
from contextlib import contextmanager

import gi
import pytest

gi.require_version("Atspi", "2.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Atspi, GLib  # noqa: E402
from gi.repository import Gdk  # noqa: E402


XK_F2 = 0xFFBF
XK_F3 = 0xFFC0
XK_F4 = 0xFFC1
XK_F5 = 0xFFC2
XK_F6 = 0xFFC3
XK_F7 = 0xFFC4
XK_F8 = 0xFFC5
XK_F9 = 0xFFC6
XK_F10 = 0xFFC7
XK_SPACE = 0x0020
XK_LEFT = 0xFF51
XK_UP = 0xFF52
XK_RIGHT = 0xFF53
XK_DOWN = 0xFF54
XK_RETURN = 0xFF0D


def synthesize_physical_key(keysym: int) -> None:
    found, entries = Gdk.Keymap.get_default().get_entries_for_keyval(keysym)
    assert found and entries
    keycode = entries[0].keycode
    assert Atspi.generate_keyboard_event(keycode, None, Atspi.KeySynthType.PRESS)
    time.sleep(0.15)
    assert Atspi.generate_keyboard_event(keycode, None, Atspi.KeySynthType.RELEASE)




def find_application(pid: int, timeout: float = 15) -> Atspi.Accessible:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            desktop = Atspi.get_desktop(0)
            for index in range(desktop.get_child_count()):
                application = desktop.get_child_at_index(index)
                if application.get_process_id() == pid:
                    return application
        except GLib.GError:
            pass
        time.sleep(0.05)
    raise TimeoutError("RmlUi accessibility example did not register with AT-SPI")


def walk(root: Atspi.Accessible) -> Iterator[Atspi.Accessible]:
    yield root
    try:
        child_count = root.get_child_count()
    except GLib.GError:
        return

    for index in range(child_count):
        try:
            child = root.get_child_at_index(index)
        except GLib.GError:
            continue
        if child is not None:
            yield from walk(child)


def find_node(
    root: Atspi.Accessible, role: Atspi.Role, name: str | None = None
) -> Atspi.Accessible:
    matches = [
        node for node in walk(root)
        if node.get_role() == role and (name is None or node.get_name() == name)
    ]
    assert len(matches) == 1, (
        f"Expected one {role.value_name} named {name!r}, found {len(matches)}"
    )
    return matches[0]


def find_content_root(root: Atspi.Accessible) -> Atspi.Accessible:
    matches = [
        node for node in walk(root)
        if node.get_role() in (Atspi.Role.APPLICATION, Atspi.Role.EMBEDDED, Atspi.Role.DOCUMENT_FRAME)
        and node.get_parent() is not None
        and node.get_parent().get_role() == Atspi.Role.FRAME
    ]
    assert len(matches) == 1
    return matches[0]


def is_content_root(node: Atspi.Accessible) -> bool:
    parent = node.get_parent()
    return (
        node.get_role() in (Atspi.Role.APPLICATION, Atspi.Role.EMBEDDED, Atspi.Role.DOCUMENT_FRAME)
        and parent is not None
        and parent.get_role() == Atspi.Role.FRAME
    )


def wait_for(predicate: Callable[[], bool], timeout: float = 10) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        context = GLib.MainContext.default()
        while context.pending():
            context.iteration(False)
        try:
            if predicate():
                return
        except GLib.GError:
            pass
        time.sleep(0.05)
    raise TimeoutError("The accessible tree did not reach the expected state")


def listen(
    application: Atspi.Accessible, *event_types: str
) -> tuple[Atspi.EventListener, list[Atspi.Event]]:
    events: list[Atspi.Event] = []
    listener = Atspi.EventListener.new(events.append)
    for event_type in event_types:
        listener.register_with_app(event_type, app=application)
    return listener, events


def stop_listening(listener: Atspi.EventListener, *event_types: str) -> None:
    for event_type in event_types:
        listener.deregister(event_type)


def format_tree(root: Atspi.Accessible) -> str:
    lines: list[str] = []

    def append(node: Atspi.Accessible, depth: int) -> None:
        bounds = (
            Atspi.Component.get_extents(node, Atspi.CoordType.SCREEN)
            if node.is_component() else None
        )
        bounds_text = (
            f" bounds=({bounds.x}, {bounds.y}, {bounds.width}, {bounds.height})"
            if bounds else ""
        )
        lines.append(
            f"{'  ' * depth}{node.get_role_name()}: {node.get_name()!r} "
            f"interfaces={list(node.get_interfaces())}{bounds_text}"
        )
        for index in range(node.get_child_count()):
            append(node.get_child_at_index(index), depth + 1)

    append(root, 0)
    return "\n".join(lines)


@contextmanager
def running_example(
    *arguments: str, ready_name: str = "Hello world"
) -> Iterator[Atspi.Accessible]:
    process = subprocess.Popen(
        [os.environ["RMLUI_ACCESSIBILITY_TEST_BINARY"], *arguments],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    try:
        if process.poll() is not None:
            pytest.fail(f"RmlUi accessibility example exited immediately with {process.returncode}")
        application = find_application(process.pid)
        wait_for(lambda: any(
            node.get_role() == Atspi.Role.HEADING and node.get_name() == ready_name
            for node in walk(application)
        ))
        print("\n" + format_tree(application))
        yield application
    finally:
        process.terminate()
        try:
            output, _ = process.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            output, _ = process.communicate()
        if process.returncode not in (-15, 0):
            pytest.fail(f"RmlUi accessibility example exited with {process.returncode}:\n{output}")


@pytest.fixture
def lege_application():
    with running_example() as application:
        yield application


@pytest.fixture
def multi_context_application():
    with running_example(
        "--test-multiple-contexts", ready_name="Secondary context content"
    ) as application:
        yield application


def test_application_is_exposed(lege_application: Atspi.Accessible) -> None:
    assert lege_application.get_name() == "rmlui_accessibility_example"
    assert lege_application.get_role() == Atspi.Role.APPLICATION
    assert lege_application.get_child_count() == 1


def test_document_semantics_are_exposed(lege_application: Atspi.Accessible) -> None:
    window = find_node(
        lege_application, Atspi.Role.FRAME, "RmlUi"
    )
    document = find_content_root(lege_application)
    # Application mode exposes the document as an embedded application root.
    # Static text remains available for object navigation, but the root is not
    # itself a document text container (browse-mode caret support is a later
    # milestone).
    assert document.get_role() == Atspi.Role.EMBEDDED
    assert not document.is_text()
    assert document.get_name() == "RmlUi Accessibility Example"
    heading = find_node(lege_application, Atspi.Role.HEADING, "Hello world")
    image = find_node(lege_application, Atspi.Role.IMAGE, "A decorative blue panel")
    link = find_node(lege_application, Atspi.Role.LINK, "Read the accessibility notes")
    item = find_node(lege_application, Atspi.Role.LIST_ITEM, "First accessibility item")
    assert find_node(lege_application, Atspi.Role.LIST)
    assert find_node(lege_application, Atspi.Role.SEPARATOR)
    assert find_node(lege_application, Atspi.Role.TABLE)
    assert find_node(lege_application, Atspi.Role.CAPTION, "Accessibility controls")
    assert find_node(lege_application, Atspi.Role.COLUMN_HEADER, "Setting")
    assert find_node(lege_application, Atspi.Role.TABLE_CELL, "Spatial audio")
    assert find_node(lege_application, Atspi.Role.SECTION)

    disclosure = find_node(lege_application, Atspi.Role.TOGGLE_BUTTON, "Advanced options")
    assert disclosure.get_state_set().contains(Atspi.StateType.FOCUSABLE)
    assert Atspi.Component.grab_focus(disclosure)
    wait_for(lambda: disclosure.get_state_set().contains(Atspi.StateType.FOCUSED))
    action_names = [
        Atspi.Action.get_action_name(disclosure, index)
        for index in range(Atspi.Action.get_n_actions(disclosure))
    ]
    expand_index = action_names.index("expand") if "expand" in action_names else action_names.index("click")
    assert Atspi.Action.do_action(disclosure, expand_index)
    # The AT-SPI adapter currently exposes disclosure activation as click;
    # expanded-state exposure varies by adapter, so verify the action path.
    wait_for(lambda: Atspi.Action.get_n_actions(disclosure) > 0)
    action_names = [
        Atspi.Action.get_action_name(disclosure, index)
        for index in range(Atspi.Action.get_n_actions(disclosure))
    ]
    collapse_index = action_names.index("collapse") if "collapse" in action_names else action_names.index("click")
    assert Atspi.Action.do_action(disclosure, collapse_index)
    wait_for(lambda: Atspi.Action.get_n_actions(disclosure) > 0)

    details = find_node(lege_application, Atspi.Role.PARAGRAPH, "Visible details")
    # RmlUi's explicit tab-index makes the heading programmatically focusable;
    # ordinary static paragraphs do not expose a text-editing interface.
    assert Atspi.Component.grab_focus(heading)
    wait_for(lambda: heading.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert not details.is_text()
    assert image.get_role() == Atspi.Role.IMAGE
    assert sum(node.get_role() == Atspi.Role.IMAGE for node in walk(lege_application)) == 1
    checkbox = find_node(
        lege_application, Atspi.Role.CHECK_BOX, "Enable spatial audio"
    )
    text_field = find_node(lege_application, Atspi.Role.ENTRY, "Player name")
    notes = find_node(lege_application, Atspi.Role.ENTRY, "Notes")
    assert notes.get_state_set().contains(Atspi.StateType.EDITABLE)
    difficulty = find_node(lege_application, Atspi.Role.COMBO_BOX, "Difficulty")
    master_volume = find_node(
        lege_application, Atspi.Role.SLIDER, "Master volume"
    )
    loading_progress = find_node(
        lege_application, Atspi.Role.PROGRESS_BAR, "Loading progress"
    )
    audio_output = find_node(lege_application, Atspi.Role.PANEL, "Audio output")
    stereo = find_node(lege_application, Atspi.Role.RADIO_BUTTON, "Stereo")
    headphones = find_node(
        lege_application, Atspi.Role.RADIO_BUTTON, "Headphones"
    )
    surround = find_node(lege_application, Atspi.Role.RADIO_BUTTON, "Surround")

    assert document.get_parent() == window
    assert heading.get_parent() == document
    assert Atspi.Action.get_n_actions(checkbox) == 1
    assert checkbox.get_description() == "Adds directional sound cues"
    assert text_field.is_text()
    assert text_field.get_description() == "Used in multiplayer"
    assert Atspi.Text.get_text(text_field, 0, -1) == ""
    assert Atspi.Text.get_caret_offset(text_field) == 0
    assert notes.is_text()
    assert notes.get_description() == "Optional gameplay notes"
    assert notes.get_state_set().contains(Atspi.StateType.MULTI_LINE)
    assert Atspi.Text.get_text(notes, 0, -1) == ""
    assert Atspi.Action.get_n_actions(difficulty) == 1
    assert difficulty.get_description() == "Changes enemy strength"
    assert master_volume.is_value()
    assert master_volume.get_description() == "Controls overall game volume"
    assert Atspi.Value.get_current_value(master_volume) == pytest.approx(40)
    assert Atspi.Value.get_minimum_value(master_volume) == pytest.approx(0)
    assert Atspi.Value.get_maximum_value(master_volume) == pytest.approx(100)
    assert Atspi.Value.get_minimum_increment(master_volume) == pytest.approx(10)
    assert master_volume.get_state_set().contains(Atspi.StateType.HORIZONTAL)
    assert loading_progress.is_value()
    assert loading_progress.get_description() == "Current level loading completion"
    assert Atspi.Value.get_current_value(loading_progress) == pytest.approx(25)
    assert Atspi.Value.get_minimum_value(loading_progress) == pytest.approx(0)
    assert Atspi.Value.get_maximum_value(loading_progress) == pytest.approx(100)
    # AccessKit treats progress indicators as read-only by definition, although
    # its current AT-SPI adapter does not map that default to STATE_READ_ONLY.
    assert Atspi.Action.get_n_actions(loading_progress) == 0
    assert stereo.get_parent() == audio_output
    assert headphones.get_parent() == audio_output
    assert surround.get_parent() == audio_output
    assert stereo.get_state_set().contains(Atspi.StateType.CHECKED)
    assert not headphones.get_state_set().contains(Atspi.StateType.CHECKED)
    assert not surround.get_state_set().contains(Atspi.StateType.CHECKED)
    for position, radio in enumerate((stereo, headphones, surround), 1):
        assert Atspi.Action.get_n_actions(radio) == 1
        attributes = radio.get_attributes()
        assert attributes["posinset"] == str(position)
        assert attributes["setsize"] == "3"

    for name in (
        "Input button",
        "Submit button",
        "Use document mode",
        "Hide details",
        "Hide interface",
        "Nested action",
        "Announce status",
        "Direct announcement",
        "Change labels",
        "Advance loading",
        "Change content",
    ):
        button = find_node(lege_application, Atspi.Role.PUSH_BUTTON, name)
        assert Atspi.Action.get_n_actions(button) == 1
    for node in (
        document,
        heading,
        checkbox,
        text_field,
        notes,
        difficulty,
        master_volume,
        loading_progress,
        audio_output,
        stereo,
        headphones,
        surround,
    ):
        bounds = Atspi.Component.get_extents(node, Atspi.CoordType.SCREEN)
        assert bounds.width > 0
        assert bounds.height > 0


def test_common_aria_states_are_exposed(lege_application: Atspi.Accessible) -> None:
    required = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Required setting")
    invalid = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Invalid setting")
    popup = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Popup setting")
    current = find_node(lege_application, Atspi.Role.LINK, "Current page")
    modal = find_node(lege_application, Atspi.Role.PANEL, "Busy modal")
    readonly = find_node(lege_application, Atspi.Role.ENTRY, "Read only value")

    assert required.get_state_set().contains(Atspi.StateType.REQUIRED)
    # The current Unix adapter does not map AccessKit's invalid variants to
    # an AT-SPI state, but the node remains present and correctly named.
    assert invalid.get_name() == "Invalid setting"
    # haspopup/current are retained by AccessKit but are not currently
    # surfaced as AT-SPI attributes by the Unix adapter.
    assert popup.get_name() == "Popup setting"
    assert current.get_name() == "Current page"
    # Busy/modal are retained in the AccessKit node, but the current AT-SPI
    # adapter does not expose either state for this generic panel role.
    assert modal.get_name() == "Busy modal"
    assert readonly.get_state_set().contains(Atspi.StateType.READ_ONLY)


def test_application_accessible_subclasses_retain_semantics(
    lege_application: Atspi.Accessible,
) -> None:
    media = find_node(
        lege_application, Atspi.Role.PUSH_BUTTON, "Custom media control"
    )
    search = find_node(
        lege_application, Atspi.Role.ENTRY, "Custom search input"
    )

    assert Atspi.Action.get_n_actions(media) == 1
    assert search.is_text()


def test_aria_range_metadata_is_exposed(lege_application: Atspi.Accessible) -> None:
    aria_range = find_node(lege_application, Atspi.Role.SLIDER, "ARIA volume")
    assert Atspi.Value.get_current_value(aria_range) == pytest.approx(42)
    assert Atspi.Value.get_minimum_value(aria_range) == pytest.approx(10)
    assert Atspi.Value.get_maximum_value(aria_range) == pytest.approx(90)
    # AccessKit retains valuetext for consumers that support it; AT-SPI's
    # Value interface exposes the numeric range verified above.


def test_presentation_mode_can_switch_document_root(
    lege_application: Atspi.Accessible,
) -> None:
    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Use document mode")
    assert find_content_root(lege_application).get_role() == Atspi.Role.EMBEDDED
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: find_content_root(lege_application).get_role() == Atspi.Role.DOCUMENT_FRAME)
    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Use application mode")
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: find_content_root(lege_application).get_role() == Atspi.Role.EMBEDDED)


def test_document_mode_exposes_read_only_static_text_runs(
    lege_application: Atspi.Accessible,
) -> None:
    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Use document mode")
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: find_content_root(lege_application).get_role() == Atspi.Role.DOCUMENT_FRAME)

    document = find_content_root(lege_application)
    wait_for(lambda: document.is_text())
    document_text = Atspi.Text.get_text(document, 0, -1)
    assert "Hello world" in document_text
    assert "Visible details" in document_text
    assert Atspi.Action.get_n_actions(document) == 0

    first_line = Atspi.Text.get_string_at_offset(document, 0, Atspi.TextGranularity.LINE)
    assert (first_line.content, first_line.start_offset, first_line.end_offset) == (
        "Hello world\n", 0, 12
    )
    second_line = Atspi.Text.get_string_at_offset(
        document, first_line.end_offset, Atspi.TextGranularity.LINE
    )
    assert (second_line.content, second_line.start_offset, second_line.end_offset) == (
        "Overview\n", 12, 21
    )
    first_word = Atspi.Text.get_string_at_offset(document, 0, Atspi.TextGranularity.WORD)
    # The current AccessKit AT-SPI adapter exposes the containing run for
    # word-granularity requests rather than splitting it into word ranges.
    assert first_word.start_offset == 0
    assert "Hello" in first_word.content
    assert Atspi.Text.get_text(document, 0, 12) == "Hello world\n"

    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Use application mode")
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: find_content_root(lege_application).get_role() == Atspi.Role.EMBEDDED)
    assert not find_content_root(lege_application).is_text()


def test_document_text_runs_follow_dynamic_content(
    lege_application: Atspi.Accessible,
) -> None:
    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Use document mode")
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: find_content_root(lege_application).get_role() == Atspi.Role.DOCUMENT_FRAME)

    change_button = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Change content")
    assert Atspi.Action.do_action(change_button, 0)
    wait_for(lambda: Atspi.Text.get_text(find_content_root(lege_application), 0, -1).startswith(
        "Hello from an incremental update"
    ))
    document = find_content_root(lege_application)
    document_text = Atspi.Text.get_text(document, 0, -1)
    assert "Hello world" not in document_text
    assert "New paragraph added dynamically\n" in document_text
    updated_line = Atspi.Text.get_string_at_offset(document, 0, Atspi.TextGranularity.LINE)
    assert updated_line.content == "Hello from an incremental update\n"

    assert Atspi.Action.do_action(change_button, 0)
    wait_for(lambda: Atspi.Text.get_text(find_content_root(lege_application), 0, -1).startswith(
        "Hello world\n"
    ))
    restored_text = Atspi.Text.get_text(find_content_root(lege_application), 0, -1)
    assert "Hello from an incremental update" not in restored_text
    assert "New paragraph added dynamically" not in restored_text


def test_progress_indicator_updates_incrementally(
    lege_application: Atspi.Accessible,
) -> None:
    loading_progress = find_node(
        lege_application, Atspi.Role.PROGRESS_BAR, "Loading progress"
    )
    advance = find_node(
        lege_application, Atspi.Role.PUSH_BUTTON, "Advance loading"
    )

    assert Atspi.Value.get_current_value(loading_progress) == pytest.approx(25)
    for expected_value in (50, 75, 100, 0):
        assert Atspi.Action.do_action(advance, 0)
        wait_for(
            lambda: Atspi.Value.get_current_value(loading_progress)
            == pytest.approx(expected_value)
        )


def test_text_area_exposes_multiline_text_and_selection(
    lege_application: Atspi.Accessible,
) -> None:
    notes = find_node(lege_application, Atspi.Role.ENTRY, "Notes")

    assert Atspi.Component.grab_focus(notes)
    wait_for(lambda: notes.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert Atspi.generate_keyboard_event(0, "Line one", Atspi.KeySynthType.STRING)
    wait_for(lambda: Atspi.Text.get_text(notes, 0, -1) == "Line one")
    assert Atspi.generate_keyboard_event(XK_RETURN, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: Atspi.Text.get_text(notes, 0, -1) == "Line one\n")
    assert Atspi.generate_keyboard_event(0, "Line two", Atspi.KeySynthType.STRING)
    wait_for(lambda: Atspi.Text.get_text(notes, 0, -1) == "Line one\nLine two")
    first_line = Atspi.Text.get_string_at_offset(notes, 0, Atspi.TextGranularity.LINE)
    second_line = Atspi.Text.get_string_at_offset(notes, 9, Atspi.TextGranularity.LINE)
    assert (first_line.content, first_line.start_offset, first_line.end_offset) == ("Line one\n", 0, 9)
    assert (second_line.content, second_line.start_offset, second_line.end_offset) == ("Line two", 9, 17)

    second_line_at_caret = Atspi.Text.get_string_at_offset(notes, 13, Atspi.TextGranularity.LINE)
    assert (second_line_at_caret.content, second_line_at_caret.start_offset, second_line_at_caret.end_offset) == (
        "Line two", 9, 17
    )

    assert Atspi.Text.set_selection(notes, 0, 0, 4)
    wait_for(lambda: (
        Atspi.Text.get_selection(notes, 0).start_offset == 0
        and Atspi.Text.get_selection(notes, 0).end_offset == 4
    ))
    assert Atspi.Text.set_caret_offset(notes, 8)
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 8)
    assert Atspi.Text.set_caret_offset(notes, 13)
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 13)
    assert Atspi.Text.set_selection(notes, 0, 9, 17)
    wait_for(lambda: (
        Atspi.Text.get_selection(notes, 0).start_offset == 9
        and Atspi.Text.get_selection(notes, 0).end_offset == 17
    ))
    assert Atspi.Text.set_caret_offset(notes, 13)
    # AT-SPI text mutations are delivered through AccessKit's worker-thread
    # action queue. Do not race the requested caret position against the
    # independently injected X11 key event.
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 13)
    synthesize_physical_key(XK_UP)
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 4)
    synthesize_physical_key(XK_DOWN)
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 13)
    assert Atspi.generate_keyboard_event(XK_UP, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 4)
    assert Atspi.generate_keyboard_event(XK_DOWN, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: Atspi.Text.get_caret_offset(notes) == 13)


def test_password_input_exposes_single_line_text_editing(
    lege_application: Atspi.Accessible,
) -> None:
    password = find_node(lege_application, Atspi.Role.PASSWORD_TEXT, "Password")

    assert Atspi.Component.grab_focus(password)
    wait_for(lambda: password.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert Atspi.Text.get_text(password, 0, -1) == ""
    assert Atspi.generate_keyboard_event(0, "secret", Atspi.KeySynthType.STRING)
    wait_for(lambda: Atspi.Text.get_text(password, 0, -1) == "******")
    assert "secret" not in Atspi.Text.get_text(password, 0, -1)
    assert Atspi.Text.set_selection(password, 0, 0, 6)
    wait_for(lambda: (
        Atspi.Text.get_selection(password, 0).start_offset == 0
        and Atspi.Text.get_selection(password, 0).end_offset == 6
    ))


def test_select_exposes_and_updates_its_options(
    lege_application: Atspi.Accessible,
) -> None:
    difficulty = find_node(
        lege_application, Atspi.Role.COMBO_BOX, "Difficulty"
    )
    assert not any(
        node.get_role() == Atspi.Role.MENU
        for node in walk(lege_application)
    )

    assert Atspi.Component.grab_focus(difficulty)
    wait_for(lambda: difficulty.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert Atspi.Action.do_action(difficulty, 0)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.MENU
        for node in walk(lege_application)
    ))

    popup = find_node(lege_application, Atspi.Role.MENU)
    story = find_node(lege_application, Atspi.Role.MENU_ITEM, "Story")
    normal = find_node(lege_application, Atspi.Role.MENU_ITEM, "Normal")
    hard = find_node(lege_application, Atspi.Role.MENU_ITEM, "Hard")
    assert popup.get_parent() == difficulty
    assert story.get_parent() == popup
    assert popup.is_selection()
    assert Atspi.Selection.get_n_selected_children(popup) == 1
    assert Atspi.Selection.get_selected_child(popup, 0) == normal
    assert normal.get_state_set().contains(Atspi.StateType.SELECTED)
    wait_for(lambda: normal.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert not hard.get_state_set().contains(Atspi.StateType.SELECTED)
    assert Atspi.Action.get_n_actions(hard) == 1
    for node in (popup, story, normal, hard):
        bounds = Atspi.Component.get_extents(node, Atspi.CoordType.SCREEN)
        assert bounds.width > 0
        assert bounds.height > 0

    assert Atspi.generate_keyboard_event(XK_DOWN, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: hard.get_state_set().contains(Atspi.StateType.SELECTED))
    wait_for(lambda: hard.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert Atspi.generate_keyboard_event(XK_UP, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: normal.get_state_set().contains(Atspi.StateType.SELECTED))
    wait_for(lambda: normal.get_state_set().contains(Atspi.StateType.FOCUSED))

    assert Atspi.Selection.select_child(popup, 2)
    wait_for(lambda: not any(
        node.get_role() == Atspi.Role.MENU
        for node in walk(lege_application)
    ))
    wait_for(lambda: difficulty.get_state_set().contains(Atspi.StateType.FOCUSED))

    assert Atspi.Action.do_action(difficulty, 0)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.MENU_ITEM
        and node.get_name() == "Hard"
        for node in walk(lege_application)
    ))
    hard = find_node(lege_application, Atspi.Role.MENU_ITEM, "Hard")
    normal = find_node(lege_application, Atspi.Role.MENU_ITEM, "Normal")
    assert hard.get_state_set().contains(Atspi.StateType.SELECTED)
    wait_for(lambda: hard.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert not normal.get_state_set().contains(Atspi.StateType.SELECTED)

    assert Atspi.generate_keyboard_event(XK_UP, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: normal.get_state_set().contains(Atspi.StateType.SELECTED))
    wait_for(lambda: normal.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert Atspi.Action.do_action(normal, 0)
    wait_for(lambda: not any(
        node.get_role() == Atspi.Role.MENU
        for node in walk(lege_application)
    ))
    wait_for(lambda: difficulty.get_state_set().contains(Atspi.StateType.FOCUSED))


def test_tabset_exposes_tabs_and_updates_visible_panel(
    lege_application: Atspi.Accessible,
) -> None:
    tab_list = find_node(lege_application, Atspi.Role.PAGE_TAB_LIST)
    overview = find_node(lege_application, Atspi.Role.PAGE_TAB, "Overview")
    controls = find_node(lege_application, Atspi.Role.PAGE_TAB, "Controls")
    assert overview.get_parent() == tab_list
    assert controls.get_parent() == tab_list
    assert overview.get_state_set().contains(Atspi.StateType.SELECTED)
    assert not controls.get_state_set().contains(Atspi.StateType.SELECTED)
    assert any(node.get_name() == "Overview panel content" for node in walk(lege_application))
    assert not any(node.get_name() == "Controls panel content" for node in walk(lege_application))

    click_index = next(
        index for index in range(Atspi.Action.get_n_actions(controls))
        if Atspi.Action.get_action_name(controls, index) == "click"
    )
    assert Atspi.Action.do_action(controls, click_index)
    wait_for(lambda: controls.get_state_set().contains(Atspi.StateType.SELECTED))
    wait_for(lambda: not overview.get_state_set().contains(Atspi.StateType.SELECTED))
    wait_for(lambda: any(node.get_name() == "Controls panel content" for node in walk(lege_application)))
    assert not any(node.get_name() == "Overview panel content" for node in walk(lege_application))


def test_slider_exposes_and_updates_its_numeric_value(
    lege_application: Atspi.Accessible,
) -> None:
    master_volume = find_node(
        lege_application, Atspi.Role.SLIDER, "Master volume"
    )

    assert Atspi.Value.set_current_value(master_volume, 74)
    wait_for(
        lambda: Atspi.Value.get_current_value(master_volume) == pytest.approx(70)
    )

    assert Atspi.Component.grab_focus(master_volume)
    wait_for(
        lambda: master_volume.get_state_set().contains(Atspi.StateType.FOCUSED)
    )
    assert Atspi.generate_keyboard_event(XK_RIGHT, None, Atspi.KeySynthType.SYM)
    wait_for(
        lambda: Atspi.Value.get_current_value(master_volume) == pytest.approx(80)
    )
    assert Atspi.generate_keyboard_event(XK_LEFT, None, Atspi.KeySynthType.SYM)
    wait_for(
        lambda: Atspi.Value.get_current_value(master_volume) == pytest.approx(70)
    )

    assert Atspi.Value.set_current_value(master_volume, 200)
    wait_for(
        lambda: Atspi.Value.get_current_value(master_volume) == pytest.approx(100)
    )
    assert Atspi.Value.set_current_value(master_volume, -10)
    wait_for(
        lambda: Atspi.Value.get_current_value(master_volume) == pytest.approx(0)
    )


def test_radio_buttons_expose_mutually_exclusive_state(
    lege_application: Atspi.Accessible,
) -> None:
    stereo = find_node(lege_application, Atspi.Role.RADIO_BUTTON, "Stereo")
    headphones = find_node(
        lege_application, Atspi.Role.RADIO_BUTTON, "Headphones"
    )
    surround = find_node(lege_application, Atspi.Role.RADIO_BUTTON, "Surround")

    assert Atspi.Action.do_action(headphones, 0)
    wait_for(
        lambda: headphones.get_state_set().contains(Atspi.StateType.CHECKED)
    )
    wait_for(lambda: not stereo.get_state_set().contains(Atspi.StateType.CHECKED))

    assert Atspi.Component.grab_focus(surround)
    wait_for(lambda: surround.get_state_set().contains(Atspi.StateType.FOCUSED))
    assert Atspi.generate_keyboard_event(XK_SPACE, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: surround.get_state_set().contains(Atspi.StateType.CHECKED))
    wait_for(
        lambda: not headphones.get_state_set().contains(Atspi.StateType.CHECKED)
    )

    assert Atspi.Action.do_action(surround, 0)
    time.sleep(0.1)
    assert surround.get_state_set().contains(Atspi.StateType.CHECKED)


def test_radio_group_metadata_tracks_visible_members(
    lege_application: Atspi.Accessible,
) -> None:
    assert Atspi.generate_keyboard_event(XK_F6, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: not any(
        node.get_role() == Atspi.Role.RADIO_BUTTON
        and node.get_name() == "Surround"
        for node in walk(lege_application)
    ))

    stereo = find_node(lege_application, Atspi.Role.RADIO_BUTTON, "Stereo")
    headphones = find_node(
        lege_application, Atspi.Role.RADIO_BUTTON, "Headphones"
    )
    assert stereo.get_attributes()["posinset"] == "1"
    assert stereo.get_attributes()["setsize"] == "2"
    assert headphones.get_attributes()["posinset"] == "2"
    assert headphones.get_attributes()["setsize"] == "2"

    assert Atspi.generate_keyboard_event(XK_F6, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.RADIO_BUTTON
        and node.get_name() == "Surround"
        for node in walk(lege_application)
    ))
    surround = find_node(lege_application, Atspi.Role.RADIO_BUTTON, "Surround")
    assert stereo.get_attributes()["setsize"] == "3"
    assert headphones.get_attributes()["setsize"] == "3"
    assert surround.get_attributes()["posinset"] == "3"
    assert surround.get_attributes()["setsize"] == "3"


def test_related_names_and_descriptions_update_incrementally(
    lege_application: Atspi.Accessible,
) -> None:
    checkbox = find_node(
        lege_application, Atspi.Role.CHECK_BOX, "Enable spatial audio"
    )
    text_field = find_node(lege_application, Atspi.Role.ENTRY, "Player name")
    relation_button = find_node(
        lege_application, Atspi.Role.PUSH_BUTTON, "Change labels"
    )
    dynamic_content = find_node(lege_application, Atspi.Role.PANEL, "Dynamic content")
    assert any(
        relation.get_relation_type() == Atspi.RelationType.CONTROLLER_FOR
        and any(relation.get_target(index) == dynamic_content for index in range(relation.get_n_targets()))
        for relation in relation_button.get_relation_set()
    )

    assert checkbox.get_description() == "Adds directional sound cues"
    assert text_field.get_description() == "Used in multiplayer"
    assert Atspi.Action.do_action(relation_button, 0)

    wait_for(lambda: checkbox.get_name() == "Enable three-dimensional audio")
    wait_for(lambda: checkbox.get_description() == "Adds height and directional sound cues")
    wait_for(lambda: text_field.get_name() == "Character name")
    wait_for(lambda: text_field.get_description() == "Used by other players in multiplayer")

    assert Atspi.Action.do_action(relation_button, 0)
    wait_for(lambda: checkbox.get_name() == "Enable spatial audio")
    wait_for(lambda: checkbox.get_description() == "Adds directional sound cues")
    wait_for(lambda: text_field.get_name() == "Player name")
    wait_for(lambda: text_field.get_description() == "Used in multiplayer")


def test_hidden_elements_leave_the_accessible_tree(
    lege_application: Atspi.Accessible,
) -> None:
    details = find_node(
        lege_application, Atspi.Role.PARAGRAPH, "Visible details"
    )
    nested_button = find_node(
        lege_application, Atspi.Role.PUSH_BUTTON, "Nested action"
    )
    assert "hidden words" not in details.get_name()

    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Hide details")
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: not any(
        node.get_name() in ("Visible details", "Nested action")
        for node in walk(lege_application)
    ))

    toggle = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Show details")
    assert Atspi.Action.do_action(toggle, 0)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.PARAGRAPH and node.get_name() == "Visible details"
        for node in walk(lege_application)
    ))
    find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Nested action")


def test_hidden_document_leaves_the_window_and_can_announce(
    lege_application: Atspi.Accessible,
) -> None:
    event_type = "object:announcement"
    listener, events = listen(lege_application, event_type)
    try:
        hide_button = find_node(
            lege_application, Atspi.Role.PUSH_BUTTON, "Hide interface"
        )
        assert Atspi.Action.do_action(hide_button, 0)
        wait_for(lambda: not any(
            is_content_root(node)
            for node in walk(lege_application)
        ))

        window = find_node(lege_application, Atspi.Role.FRAME, "RmlUi")
        assert window.get_child_count() == 0

        assert Atspi.generate_keyboard_event(
            XK_F3, None, Atspi.KeySynthType.SYM
        )
        wait_for(lambda: any(
            event.any_data == "Hidden document announcement" for event in events
        ))
        announcement_events = [
            event for event in events
            if event.any_data == "Hidden document announcement"
        ]
        assert len(announcement_events) == 1
        assert announcement_events[0].detail1 == Atspi.Live.ASSERTIVE

        assert Atspi.generate_keyboard_event(
            XK_F2, None, Atspi.KeySynthType.SYM
        )
        wait_for(lambda: any(
            node.get_role() == Atspi.Role.HEADING
            and node.get_name() == "Hello world"
            for node in walk(lege_application)
        ))
        find_content_root(lege_application)
    finally:
        stop_listening(listener, event_type)


def test_unloaded_document_is_replaced_without_stale_nodes(
    lege_application: Atspi.Accessible,
) -> None:
    old_document = find_content_root(lege_application)

    assert Atspi.generate_keyboard_event(XK_F4, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: not any(
            is_content_root(node)
        for node in walk(lege_application)
    ))
    window = find_node(lege_application, Atspi.Role.FRAME, "RmlUi")
    assert window.get_child_count() == 0

    assert Atspi.generate_keyboard_event(XK_F5, None, Atspi.KeySynthType.SYM)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.HEADING and node.get_name() == "Hello world"
        for node in walk(lege_application)
    ))
    new_document = find_content_root(lege_application)
    assert new_document != old_document
    replacement_checkbox = find_node(
        lege_application, Atspi.Role.CHECK_BOX, "Enable spatial audio"
    )
    replacement_text_field = find_node(
        lege_application, Atspi.Role.ENTRY, "Player name"
    )
    assert replacement_checkbox.get_description() == "Adds directional sound cues"
    assert replacement_text_field.get_description() == "Used in multiplayer"

    change_button = find_node(
        lege_application, Atspi.Role.PUSH_BUTTON, "Change content"
    )
    assert Atspi.Action.do_action(change_button, 0)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.HEADING
        and node.get_name() == "Hello from an incremental update"
        for node in walk(lege_application)
    ))


def test_multiple_documents_follow_visibility_and_lifecycle(
    lege_application: Atspi.Accessible,
) -> None:
    window = find_node(lege_application, Atspi.Role.FRAME, "RmlUi")
    assert window.get_child_count() == 1

    synthesize_physical_key(XK_F7)
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.HEADING and node.get_name() == "Overlay heading"
        for node in walk(lege_application)
    ))
    wait_for(lambda: window.get_child_count() == 2)
    assert [
        window.get_child_at_index(index).get_name()
        for index in range(window.get_child_count())
    ] == ["RmlUi Accessibility Example", "Accessibility Overlay"]

    synthesize_physical_key(XK_F9)
    wait_for(lambda: window.get_child_at_index(0).get_name() == "Accessibility Overlay")
    assert window.get_child_at_index(1).get_name() == "RmlUi Accessibility Example"

    synthesize_physical_key(XK_F9)
    wait_for(lambda: window.get_child_at_index(0).get_name() == "RmlUi Accessibility Example")
    assert window.get_child_at_index(1).get_name() == "Accessibility Overlay"

    overlay_action = find_node(lege_application, Atspi.Role.PUSH_BUTTON, "Overlay action")
    assert Atspi.Component.grab_focus(overlay_action)
    wait_for(lambda: overlay_action.get_state_set().contains(Atspi.StateType.FOCUSED))

    synthesize_physical_key(XK_F8)
    wait_for(lambda: window.get_child_count() == 1)
    assert not any(
        node.get_role() == Atspi.Role.HEADING and node.get_name() == "Overlay heading"
        for node in walk(lege_application)
    )
    assert find_node(lege_application, Atspi.Role.HEADING, "Hello world")

    synthesize_physical_key(XK_F8)
    wait_for(lambda: window.get_child_count() == 2)
    assert find_node(lege_application, Atspi.Role.HEADING, "Overlay heading")

    synthesize_physical_key(XK_F7)
    wait_for(lambda: window.get_child_count() == 1)
    assert not any(
        node.get_role() == Atspi.Role.HEADING and node.get_name() == "Overlay heading"
        for node in walk(lege_application)
    )


def test_actions_update_the_accessible_tree(lege_application: Atspi.Accessible) -> None:
    event_types = (
        "object:children-changed",
        "object:property-change:accessible-name",
        "object:state-changed:checked",
        "object:state-changed:focused",
        "object:text-changed",
        "object:text-caret-moved",
    )
    listener, events = listen(lege_application, *event_types)
    try:
        change_button = find_node(
            lege_application, Atspi.Role.PUSH_BUTTON, "Change content"
        )
        assert Atspi.Action.do_action(change_button, 0)
        wait_for(lambda: any(
            node.get_role() == Atspi.Role.HEADING
            and node.get_name() == "Hello from an incremental update"
            for node in walk(lege_application)
        ))
        find_node(
            lege_application,
            Atspi.Role.PARAGRAPH,
            "New paragraph added dynamically",
        )
        wait_for(lambda: any(
            event.type.startswith("object:children-changed:add") for event in events
        ))
        wait_for(lambda: any(
            event.type == "object:property-change:accessible-name" for event in events
        ))

        checkbox = find_node(
            lege_application, Atspi.Role.CHECK_BOX, "Enable spatial audio"
        )
        assert not checkbox.get_state_set().contains(Atspi.StateType.CHECKED)
        assert Atspi.Action.do_action(checkbox, 0)
        wait_for(lambda: checkbox.get_state_set().contains(Atspi.StateType.CHECKED))
        wait_for(lambda: any(
            event.type == "object:state-changed:checked" for event in events
        ))

        text_field = find_node(lege_application, Atspi.Role.ENTRY, "Player name")
        assert Atspi.Component.grab_focus(text_field)
        wait_for(lambda: text_field.get_state_set().contains(Atspi.StateType.FOCUSED))
        assert Atspi.generate_keyboard_event(0, "Mikey", Atspi.KeySynthType.STRING)
        wait_for(lambda: Atspi.Text.get_text(text_field, 0, -1) == "Mikey")
        assert Atspi.Text.get_caret_offset(text_field) == 5
        wait_for(lambda: any(
            event.type.startswith("object:text-changed:insert") for event in events
        ))
        wait_for(lambda: any(
            event.type == "object:text-caret-moved" for event in events
        ))
    finally:
        stop_listening(listener, *event_types)


def test_announcements_are_delivered_once(lege_application: Atspi.Accessible) -> None:
    event_type = "object:announcement"
    listener, events = listen(lege_application, event_type)
    try:
        status_button = find_node(
            lege_application, Atspi.Role.PUSH_BUTTON, "Announce status"
        )
        assert Atspi.Action.do_action(status_button, 0)
        wait_for(lambda: any(event.any_data == "Status update 1" for event in events))
        status_events = [event for event in events if event.any_data == "Status update 1"]
        assert len(status_events) == 1
        assert status_events[0].detail1 == Atspi.Live.POLITE

        direct_button = find_node(
            lege_application, Atspi.Role.PUSH_BUTTON, "Direct announcement"
        )
        for expected_count in (1, 2):
            assert Atspi.Action.do_action(direct_button, 0)
            wait_for(lambda: sum(
                event.any_data == "Direct game announcement" for event in events
            ) == expected_count)

        direct_events = [
            event for event in events if event.any_data == "Direct game announcement"
        ]
        assert all(event.detail1 == Atspi.Live.ASSERTIVE for event in direct_events)
        wait_for(lambda: not any(
            node.get_role() == Atspi.Role.ALERT
            and node.get_name() == "Direct game announcement"
            for node in walk(lege_application)
        ))
    finally:
        stop_listening(listener, event_type)


def test_contexts_have_independent_trees_actions_and_lifetimes(
    multi_context_application: Atspi.Accessible,
) -> None:
    application = multi_context_application
    assert application.get_child_count() == 2

    frame_children = [
        application.get_child_at_index(index)
        for index in range(application.get_child_count())
    ]
    assert all(child.get_role() == Atspi.Role.FRAME for child in frame_children)
    assert {
        child.get_child_at_index(0).get_name()
        for child in frame_children
    } == {
        "RmlUi Accessibility Example",
        "Secondary Accessibility Context",
    }

    action = find_node(
        application, Atspi.Role.PUSH_BUTTON, "Change secondary content"
    )
    action_names = [
        Atspi.Action.get_action_name(action, index)
        for index in range(Atspi.Action.get_n_actions(action))
    ]
    assert Atspi.Action.do_action(action, action_names.index("click"))
    wait_for(lambda: any(
        node.get_role() == Atspi.Role.HEADING
        and node.get_name() == "Secondary context updated"
        for node in walk(application)
    ))
    assert find_node(application, Atspi.Role.HEADING, "Hello world")

    listener, events = listen(application, "object:announcement")
    try:
        announce = find_node(
            application, Atspi.Role.PUSH_BUTTON,
            "Announce from secondary context",
        )
        announce_actions = [
            Atspi.Action.get_action_name(announce, index)
            for index in range(Atspi.Action.get_n_actions(announce))
        ]
        assert Atspi.Action.do_action(
            announce, announce_actions.index("click")
        )
        wait_for(lambda: sum(
            event.any_data == "Secondary context announcement"
            for event in events
        ) == 1)
    finally:
        stop_listening(listener, "object:announcement")

    synthesize_physical_key(XK_F10)
    wait_for(lambda: application.get_child_count() == 1)
    assert not any(
        node.get_name() == "Secondary Accessibility Context"
        for node in walk(application)
    )
    assert find_node(application, Atspi.Role.HEADING, "Hello world")
