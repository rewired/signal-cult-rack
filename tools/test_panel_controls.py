"""Regression tests for the Shared Kit local control inventory."""
import unittest
from unittest.mock import patch
from collections import Counter

from tools import check_panel_controls as controls


class ControlReviewTests(unittest.TestCase):
    def test_local_widgets(self):
        code = """
        class SamplePad final : public rack::widget::Widget {};
        struct Trigger : ui::Button {};
        struct LocalSelector : CustomBase {};
        struct Dial : app::Knob {};
        """
        self.assertEqual(list(controls.declarations(code)),
                         ["SamplePad", "Trigger", "LocalSelector", "Dial"])

    def test_shared_adapters_and_unrelated_code(self):
        code = """
        struct LoadButton : sc::ui::PanelActionButton {};
        struct MixerButton : public sc::ui::PanelButton {};
        // struct OldPad : widget::OpaqueWidget {};
        const char* text = "struct Example : ui::Button {";
        struct Data : Storage {};
        """
        self.assertEqual(list(controls.declarations(code)), [])

    def test_additional_definition_needs_review(self):
        current = controls.inventory()
        with patch.object(controls, "inventory", return_value=current + Counter(
                {"video/src/example.cpp NewPad": 1})):
            with self.assertRaisesRegex(SystemExit, "NewPad"):
                controls.check()
