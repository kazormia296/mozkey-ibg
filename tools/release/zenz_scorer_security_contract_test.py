from __future__ import annotations

from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]


class ZenzScorerSecurityContractTest(unittest.TestCase):
    def test_linux_keeps_fork_scorer_as_product_entrypoint(self) -> None:
        build = (ROOT / "src/zenz_scorer/BUILD.bazel").read_text(
            encoding="utf-8"
        )
        production = re.search(
            r'mozc_cc_binary\(\s*name = "mozc_zenz_scorer",(.*?)\n\)',
            build,
            flags=re.DOTALL,
        )
        self.assertIsNotNone(production)
        assert production is not None
        target = production.group(1)
        self.assertRegex(
            target,
            r'"@platforms//os:linux"\s*:\s*\[\s*"main\.cc"\s*\]',
        )
        dependencies = re.search(
            r'deps = \["//zenz:wire_protocol"\] \+ select\(\{(.*?)\n\s*\}\),',
            target,
            flags=re.DOTALL,
        )
        self.assertIsNotNone(dependencies)
        assert dependencies is not None
        default_dependencies = re.search(
            r'"//conditions:default"\s*:\s*\[(.*?)\]',
            dependencies.group(1),
            flags=re.DOTALL,
        )
        self.assertIsNotNone(default_dependencies)
        assert default_dependencies is not None
        for dependency in (
            '":json_parser"',
            '"//session:zenz_diagnostic"',
            '"//session:zenz_named_pipe_endpoint"',
        ):
            self.assertIn(dependency, default_dependencies.group(1))

        experimental = re.search(
            r'mozc_cc_binary\(\s*name = "mozc_zenz_scorer_posix",(.*?)\n\)',
            build,
            flags=re.DOTALL,
        )
        self.assertIsNotNone(experimental)
        assert experimental is not None
        self.assertIn('srcs = ["main_posix.cc"]', experimental.group(1))
        self.assertIn('"@platforms//os:linux"', experimental.group(1))

    def test_scorer_reserves_loopback_port_and_verifies_child_image(self) -> None:
        source = (ROOT / "src/zenz_scorer/main.cc").read_text(encoding="utf-8")
        for marker in (
            "class LoopbackPortReservation",
            "SO_EXCLUSIVEADDRUSE",
            "FD_CLOEXEC",
            "IsExpectedLlamaProcessImage",
            "WaitForExpectedLlamaProcessImage",
            "llama_process_identity_invalid",
        ):
            with self.subTest(marker=marker):
                self.assertIn(marker, source)

    def test_same_user_api_key_residual_is_documented(self) -> None:
        policy = (ROOT / "docs/security/offline_guarantee.md").read_text(
            encoding="utf-8"
        )
        self.assertIn("same-user residual risk is explicit", policy)
        self.assertIn("--api-key", policy)

    def test_diagnostic_runtime_and_http_request_are_reproducible(self) -> None:
        source = (ROOT / "src/zenz_scorer/main.cc").read_text(encoding="utf-8")
        for marker in (
            "MOZC_ZENZ_FLASH_ATTENTION",
            "--flash-attn",
            "runtime_args.AddString(\"flash_attention\", flash_attention)",
        ):
            with self.subTest(marker=marker):
                self.assertIn(marker, source)
        self.assertNotIn('body += "\\\"n_probs\\\":5,"', source)


if __name__ == "__main__":
    unittest.main()
