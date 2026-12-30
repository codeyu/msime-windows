#include "tests/includes/test_framework.h"

#include "clipboard/clipboard_privacy.h"

using ClipboardPrivacy::Marks;
using ClipboardPrivacy::MayRecord;

TEST_CASE(clipboard_text_without_privacy_marks_is_recorded)
{
    REQUIRE(MayRecord(Marks{}));
}

TEST_CASE(clipboard_text_marked_private_is_not_recorded)
{
    Marks excluded;
    excluded.exclude_from_monitors = true;
    REQUIRE(!MayRecord(excluded));

    Marks ignored;
    ignored.viewer_ignore = true;
    REQUIRE(!MayRecord(ignored));
}

TEST_CASE(clipboard_history_mark_follows_its_value)
{
    Marks marks;
    marks.history_mark_present = true;
    marks.history_value = 1u;
    REQUIRE(MayRecord(marks));
    marks.history_value = 0u;
    REQUIRE(!MayRecord(marks));
}

TEST_CASE(clipboard_history_mark_that_cannot_be_read_is_treated_as_private)
{
    Marks marks;
    marks.history_mark_present = true;
    REQUIRE(!MayRecord(marks));
}

TEST_CASE(clipboard_history_permission_does_not_override_another_mark)
{
    Marks marks;
    marks.history_mark_present = true;
    marks.history_value = 1u;
    marks.exclude_from_monitors = true;
    REQUIRE(!MayRecord(marks));
}
