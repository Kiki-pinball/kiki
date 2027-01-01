"""The release lock names exactly the plugin and Gadget revisions of a public release."""
import contextlib
import io
import json
import os
import re
import shutil
import subprocess
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

HOME = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HOME / "tools"))
import release_lock


def shared_workflow(name):
    return (HOME / f".github/workflows/windows-{name}.yml").read_text(encoding="utf-8")


class ReleaseLockTests(unittest.TestCase):
    def test_signing_rehearsal_has_no_release_path(self):
        text = (HOME / ".github/workflows/signing-rehearsal.yml").read_text(encoding="utf-8")
        self.assertIn("\non:\n  workflow_dispatch:\n    inputs:\n      report_only:", text)
        self.assertIn("type: boolean\n        default: false\n\npermissions: {}", text)
        self.assertIn("candidate:\n    needs: gate\n    if: github.run_attempt == '1' && !inputs.report_only", text)
        self.assertIn("!inputs.report_only && github.actor_id == vars.KIKI_SIGNING_REHEARSAL_ACTOR_ID", text)
        self.assertEqual(re.findall(r"^  (\w+):$", text.split("\njobs:\n")[1], re.M),
                         ["gate", "candidate", "qualify", "sign_windows", "finalize", "report"])
        self.assertEqual(re.findall(r"^      ([\w-]+): write$", text, re.M), ["id-token"])
        self.assertNotIn("secrets", text)
        self.assertNotIn("KIKI_GOOGLE_CLIENT_JSON", text)
        self.assertIn("!inputs.rehearsal && vars.KIKI_LIBRARY_HOST || ''", shared_workflow("build"))
        self.assertIn("!inputs.rehearsal && secrets.KIKI_GOOGLE_CLIENT_JSON || ''", shared_workflow("build"))
        self.assertEqual(text.count("rehearsal: true"), 2)
        self.assertIn("needs: [gate, candidate, qualify]", text)
        self.assertIn("needs: [gate, candidate, sign_windows]", text)
        self.assertIn("github.ref == 'refs/heads/main'", text)
        self.assertIn("github.actor == github.triggering_actor", text)
        self.assertIn("github.repository == 'Kiki-pinball/kiki' && !github.event.repository.private", text)
        self.assertIn('"$commit" == "$DISPATCH_SHA"', text)
        self.assertIn("main changed during the build", text)
        self.assertEqual(text.count("github.run_attempt == '1'"), 6)
        self.assertIn("if: always() &&", text)
        self.assertEqual(text.count("actions/upload-artifact@"), 2)
        self.assertIn("if: inputs.report_only\n        with:\n          name: signing-rehearsal\n          path: handoff.txt", text)
        self.assertIn("name: signing-rehearsal\n          path: report.json", text)
        self.assertIn("overwrite: true", text)
        self.assertIn("!inputs.report_only && steps.status.outputs.verified != 'true'", text)
        self.assertIn("python -B tools/signing_rehearsal.py verify", text)
        for item in ("windows-build", "windows-sign"):
            self.assertIn(f"uses: ./.github/workflows/{item}.yml", text)
        for workflow in (text, shared_workflow("build"), shared_workflow("sign")):
            for forbidden in ("contents: write", "actions: write", "KIKI_UPDATE_SIGNING_KEY", "secrets: inherit",
                              "release.py prepare", "release.py sign", "release.py finish", "gh release",
                              "gh workflow", "release-signer", "windows-candidate", "publish:"):
                self.assertNotIn(forbidden, workflow)
            for action in re.findall(r"uses: (\S+)", workflow):
                self.assertRegex(action, r"^(?:\./\.github/workflows/windows-(?:build|sign)\.yml|[\w.-]+/[\w./-]+@[a-f0-9]{40})$")

    def test_rehearsal_cleanup_checks_all_artifacts_even_after_failure(self):
        text = (HOME / ".github/workflows/signing-rehearsal.yml").read_text(encoding="utf-8")
        report = text.split("\n  report:\n", 1)[1]
        self.assertIn("if: always() && github.run_attempt == '1' && needs.gate.result == 'success'", report)
        self.assertIn("permissions: {}", report)
        self.assertIn("overwrite: true\n          retention-days: 14", report)
        handoff = shared_workflow("build").split("name: signing-rehearsal\n", 1)[1]
        self.assertIn("unsigned/\n            to-sign/", handoff)
        self.assertIn("retention-days: 1\n", handoff)
        readback = report.split("actions/download-artifact@", 1)[1].split("\n      - name:", 1)[0]
        self.assertEqual(readback.split("with:\n", 1)[1].strip(), "path: retained")
        status, check = [block.split("\n      - ", 1)[0] for block in report.split("        run: |\n")[1:]]
        bash = shutil.which("bash")
        if not bash or "system32" in bash.lower() or "windowsapps" in bash.lower():
            self.skipTest("requires Bash")
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            # With one artifact v8 writes directly into the requested path.
            retained = root / "retained"
            retained.mkdir()
            original = root / "report.json"
            copy = retained / "report.json"

            def run_script(script, **env):
                return subprocess.run([bash, "-c", "export PATH=/usr/bin:$PATH\n" + script], cwd=root,
                                      env=dict(os.environ, GITHUB_OUTPUT="outputs", **env), capture_output=True)

            self.assertIn("REPORT_ONLY: ${{ inputs.report_only }}", report)
            quick = run_script(status, REPORT_ONLY="true", VERIFIED="skipped", REPORT="")
            self.assertEqual(quick.returncode, 0, quick.stderr)
            self.assertEqual(json.loads(original.read_bytes()), {"rehearsal": True, "report_only": True, "verified": False})
            self.assertFalse((root / "outputs").exists())
            self.assertNotEqual(run_script(check).returncode, 0)
            for result in ("failure", "cancelled", "skipped", "success"):
                data = '{"rehearsal":true,"verified":true}'
                result_script = run_script(status, REPORT_ONLY="false", VERIFIED=result, REPORT=data)
                self.assertEqual(result_script.returncode, 0, result_script.stderr)
                self.assertEqual(json.loads(original.read_bytes()), {"rehearsal": True, "verified": result == "success"})
                self.assertEqual((root / "outputs").exists(), result == "success")
                shutil.copyfile(original, copy)
                self.assertEqual(run_script(check).returncode, 0)
            copy.write_bytes(b"changed")
            self.assertNotEqual(run_script(check).returncode, 0)
            shutil.copyfile(original, copy)
            for extra in (retained / "unsigned", retained / ".hidden"):
                extra.mkdir()
                self.assertNotEqual(run_script(check).returncode, 0)
                extra.rmdir()
            # Multiple artifacts are unpacked into separate directories.
            nested = retained / "signing-rehearsal"
            nested.mkdir()
            copy.rename(nested / "report.json")
            (retained / "other-artifact").mkdir()
            self.assertNotEqual(run_script(check).returncode, 0)

    def test_shared_windows_workflows_bind_caller_and_mode(self):
        for text in (shared_workflow("build"), shared_workflow("sign")):
            self.assertIn("\non:\n  workflow_call:\n", text)
            self.assertNotIn("\n  workflow_dispatch:", text)
            self.assertIn("rehearsal:\n        type: boolean\n        default: false", text)
            guard = text.split("    if: >-\n")[1].split("    runs-on:")[0]
            self.assertEqual(guard.count("("), guard.count(")"))
            self.assertIn("github.repository == 'Kiki-pinball/kiki' && github.ref == 'refs/heads/main'", guard)
            self.assertIn("!inputs.rehearsal && github.workflow_ref == 'Kiki-pinball/kiki/.github/workflows/release.yml@refs/heads/main'", guard)
            self.assertIn("(inputs.rehearsal && github.workflow_ref == 'Kiki-pinball/kiki/.github/workflows/signing-rehearsal.yml@refs/heads/main'", guard)
            self.assertIn("github.actor_id == vars.KIKI_SIGNING_REHEARSAL_ACTOR_ID", guard)
            self.assertIn("github.run_attempt == '1'", guard)
            for step in text.split("\n      - ")[1:]:
                if any(token in step for token in ("actions/cache/save@", "release.py check-tag", "release.py check-signing",
                                                    "name: windows-signed", "name: windows-to-sign", "name: windows-unsigned")):
                    self.assertIn("!inputs.rehearsal", step)
                if "name: signing-rehearsal" in step or "id: proof" in step:
                    self.assertIn("if: inputs.rehearsal", step)
        build = shared_workflow("build")
        restores = [step for step in build.split("\n      - ") if "actions/cache/restore@" in step]
        self.assertEqual([step.splitlines()[0] for step in restores if "if:" not in step], [
            "name: Restore the toolchain packages",
            "name: Restore the compiler cache",
            "name: Restore the plugin's dependency archives",
        ])
        self.assertNotIn("actions/cache/", shared_workflow("sign"))
        self.assertIn("cache: ${{ !inputs.rehearsal }}", build)
        self.assertIn("retention-days: 1", shared_workflow("build"))
        self.assertEqual(shared_workflow("sign").count("actions/upload-artifact@"), 1)

    def test_rehearsal_operator_check_fails_closed(self):
        text = (HOME / ".github/workflows/signing-rehearsal.yml").read_text(encoding="utf-8")
        self.assertIn("OPERATOR: ${{ vars.KIKI_SIGNING_REHEARSAL_ACTOR_ID }}", text)
        self.assertIn("ACTOR: ${{ github.actor_id }}", text)
        gate = text.split("        run: |\n", 1)[1].split("      - uses: actions/checkout@", 1)[0]
        bash = shutil.which("bash")
        if not bash or "system32" in bash.lower() or "windowsapps" in bash.lower():
            self.skipTest("requires Bash")
        for operator, actor, expected in (("", "", False), ("1", "2", False), ("0", "0", False),
                                           ("01", "01", False), ("abc", "abc", False), ("123", "123", True)):
            result = subprocess.run([bash, "-c", gate], capture_output=True,
                                    env=dict(os.environ, ACTOR=actor, OPERATOR=operator))
            self.assertEqual(result.returncode == 0, expected, (operator, actor, result.stderr))

    def test_next_tag_is_visible_to_existing_clients(self):
        key = release_lock.version_key
        versions = ["1.0.0-" + suffix for suffix in
                    ("alpha7", "alpha8", "alpha9", "alpha9.1", "alpha9.2", "alpha9.10", "beta.1")]
        for current, following in zip(versions, versions[1:]):
            self.assertTrue(release_lock.is_version(following))
            self.assertLess(key(current), key(following))
        for suffix in ("alpha10", "alpha.10"):
            self.assertLess(key("1.0.0-" + suffix), key(versions[0]))

    def test_native_rehearsal_uses_the_release_kit_builder_without_publishing(self):
        workflows = HOME / ".github/workflows"
        rehearsal = (workflows / "mac-test.yml").read_text(encoding="utf-8")
        release = (workflows / "release.yml").read_text(encoding="utf-8")
        self.assertIn("max-parallel: 1", rehearsal)
        self.assertIn("    if: github.ref == 'refs/heads/main' && github.repository == 'Kiki-pinball/kiki' "
                      "&& !github.event.repository.private", rehearsal)
        self.assertIn("on:\n  workflow_dispatch:", rehearsal)
        self.assertIn("permissions:\n  contents: read", rehearsal)
        self.assertIn("options: [all, linux-x64, both, macos-arm64, macos-x64]", rehearsal)
        self.assertEqual(rehearsal.count("persist-credentials: false"), 3)
        self.assertNotIn("write", rehearsal.replace("overwrite", ""))
        self.assertNotIn("release.py", rehearsal)
        self.assertNotIn("secrets.", rehearsal)
        self.assertNotIn("ssh-key:", rehearsal)
        def steps(text):
            return text.split("      - uses: actions/setup-python@", 1)[1].split("      - uses: actions/upload-artifact@", 1)[0]
        # The release workflow also supports optional private checkout keys.
        native = steps(release.split("  lite_linux:", 1)[1])
        public = re.sub(r"^          ssh-key: \$\{\{ secrets\.KIKI_(?:GADGET|VPX_PLUGIN)_READ_KEY \}\}\n",
                        "", native, flags=re.M)
        self.assertEqual(steps(rehearsal), public)
        for workflow in (rehearsal, release):
            self.assertIn('bash kiki/tools/build_lite_kit.sh "$TARGET"', workflow)
            self.assertIn("path: current/kiki/build/native-lite/output/", workflow)
            self.assertIn("path: current/kiki-vpx-plugin", workflow)
        self.assertNotIn("native_release.py", release)

    def test_mac_jobs_can_queue_immediately_after_tag_verification(self):
        workflow = (HOME / ".github/workflows/release.yml").read_text(encoding="utf-8")
        publish = workflow.split("\n  publish:\n")[1]
        for job, arch in (("lite_apple", "arm64"), ("lite_intel", "x64")):
            mac = workflow.split(f"\n  {job}:\n")[1].split("\n\n")[0]
            self.assertIn("    needs: gate\n", mac)
            self.assertIn(f"if: needs.gate.result == 'success' && vars.KIKI_LITE_MACOS_{arch.upper()} == 'true'", mac)
            self.assertIn(f"group: kiki-public-macos-{arch}\n      cancel-in-progress: false\n      queue: max", mac)
            self.assertIn(f"needs.{job}.result == 'success'", publish)
            self.assertIn(f"needs.{job}.outputs.sha256", publish)

    def test_checked_in_lock_names_both_hosts(self):
        lock = release_lock.load()
        self.assertEqual(set(lock["repositories"]), {"kiki-vpx-plugin", "kiki-gadget"})
        self.assertEqual(release_lock.variables(lock), {
            "PLUGIN": lock["repositories"]["kiki-vpx-plugin"], "GADGET": lock["repositories"]["kiki-gadget"]})

    def test_engine_lock_stays_free_of_host_revisions(self):
        # The runtime build ID hashes systems.lock.json, so host pins must not move it.
        text = (HOME / "systems.lock.json").read_text(encoding="utf-8")
        for name in ("kiki-vpx-plugin", "kiki-gadget", "repositories"):
            self.assertNotIn(name, text)

    def test_release_workflow_takes_the_hosts_from_the_lock(self):
        workflow = (HOME / ".github/workflows/release.yml").read_text(encoding="utf-8")
        # The inputs reach the steps through env only, and the gate job checks their form.
        self.assertEqual(re.findall(r"^      (\w+):\n        description:", workflow, re.M), ["tag", "commit", "rebuild"])
        for line in workflow.splitlines():
            if "inputs." in line:
                self.assertRegex(line, r"^(run-name: Release \$\{\{ inputs\.tag \}\}|  group: release-\$\{\{ inputs\.tag \}\}"
                                       r"|          TAG: \$\{\{ inputs\.tag \}\}|          EXPECTED: \$\{\{ inputs\.commit \}\}"
                                       r"|      rebuild: \$\{\{ inputs\.rebuild \}\})$")
        gate = workflow.split("\n  gate:\n")[1].split("\n  candidate:\n")[0]
        for line in workflow.splitlines():
            if "inputs.tag" in line or "inputs.commit" in line:
                self.assertTrue(line in gate or not line.startswith("          "), line)
        # The gate is this file's own code: no secret, no write, no script of the checkout.
        self.assertIn("    runs-on: ubuntu-latest\n    timeout-minutes: 10\n    permissions:\n      contents: read\n", gate)
        self.assertNotIn("secrets.", gate)
        self.assertNotIn("python", gate)
        # It checks the required tools with git and runs nothing from the tree.
        checks = [f'git cat-file -e "$commit:tools/{tool}" ||' for tool in
                  ("runtime_revision.py", "authenticode.py", "verify_authenticode.ps1")]
        self.assertEqual([line.strip() for line in gate.splitlines() if "tools/" in line], checks)
        for command in checks:
            self.assertLess(gate.index('git merge-base --is-ancestor'), gate.index(command))
            self.assertLess(gate.index(command), gate.index('>> "$GITHUB_OUTPUT"'))
            self.assertRegex(gate, re.escape(command) + r"\n +\{ echo [^\n]+ >&2; exit 1; \}")
        self.assertNotIn("bash ", gate)
        # The commit is required: a retry names the commit the original push named.
        self.assertIn("      commit:\n        description: The commit the tag must name (40 hex), the one its push named\n"
                      "        required: true\n", workflow)
        for check in ('[[ "$TAG" =~ ^v[0-9][0-9A-Za-z.-]{0,31}$ ]]', '[[ "$EXPECTED" =~ ^[0-9a-f]{40}$ ]]',
                      'commit=$(git rev-parse --verify --quiet "refs/tags/$TAG^{commit}")',
                      'if [[ "$commit" != "$EXPECTED" ]]; then',
                      'git merge-base --is-ancestor "$commit" refs/remotes/origin/main'):
            self.assertIn(check, gate)
        self.assertIn("          name: release-gate\n", gate)
        # Every job after it builds the commit it resolved, never the tag name.
        self.assertNotIn("refs/tags/${{", workflow)
        rest = workflow.split("\n  candidate:\n")[1]
        self.assertEqual(rest.count("          ref: ${{ needs.gate.outputs.commit }}\n"), 5)
        for job in rest.split("\n  signer:\n")[0], rest.split("\n  signer:\n")[1].split("\n  publish:\n")[0]:
            self.assertIn("    needs: gate\n", job)
        self.assertIn("    needs: [gate, candidate, signer, sign_windows, finalize, lite_linux, lite_intel, lite_apple]\n", rest)
        self.assertNotIn("KIKI_SHA", workflow)
        self.assertNotIn("config.sh", workflow)
        caller = workflow.split("\n  candidate:\n")[1].split("\n  lite_linux:\n")[0]
        self.assertIn("uses: ./.github/workflows/windows-build.yml", caller)
        for field in ("tag", "commit", "workflow"):
            self.assertIn("      " + field + ": ${{ needs.gate.outputs." + field + " }}", caller)
        self.assertNotIn("rehearsal:", caller)
        build = shared_workflow("build")
        read = build.index("tools/release_lock.py --github-env")
        for name, variable, path in (("kiki-vpx-plugin", "PLUGIN", "plugin"), ("kiki-gadget", "GADGET", "gadget")):
            checkout = (f"          repository: Kiki-pinball/{name}\n          ref: ${{{{ env.{variable} }}}}\n"
                        f"          path: {path}\n")
            self.assertLess(read, build.index(checkout))
            # The checked-out commit is compared with the lock before anything reads it.
            self.assertLess(build.index(checkout), build.index(f'verify {path} "${variable}"'))
        self.assertLess(build.index('verify plugin "$PLUGIN"'), build.index("release.py check-tag"))
        # The engine checkout keeps the bytes of the commit as well, for both gits the job uses.
        engine = next(step for step in build.split("\n      - ") if step.startswith("uses: actions/checkout@"))
        self.assertIn("GIT_CONFIG_KEY_0: core.autocrlf\n          GIT_CONFIG_VALUE_0: 'false'\n", engine)
        self.assertNotIn("repository:", engine)
        # The checked-out commit is the one the gate resolved; check-tag proves it again.
        self.assertIn("      RELEASE_COMMIT: ${{ inputs.commit }}\n", build)
        self.assertIn("          ref: ${{ inputs.commit }}\n", build)
        self.assertIn("      RELEASE_TAG: ${{ inputs.tag }}\n", build)
        self.assertLess(build.index('verify . "$RELEASE_COMMIT"'), build.index("release.py check-tag"))
        self.assertIn('release.py check-tag --tag "$env:RELEASE_TAG"', build)
        self.assertNotIn("GITHUB_SHA", workflow)
        self.assertNotIn("GITHUB_REF", workflow)
        # Both hosts accept only the SDK staged from this commit's runtime revision.
        self.assertEqual(build.count('"-Dexpected_sdk_revision=$runtime"'), 2)
        self.assertEqual(build.count("runtime=$(python -B tools/runtime_revision.py)"), 2)

    def test_a_tag_push_only_starts_the_release_on_main(self):
        tag = (HOME / ".github/workflows/tag.yml").read_text(encoding="utf-8")
        trigger = tag.split("\non:\n", 1)[1].split("\n\n", 1)[0]
        self.assertEqual(trigger, "  push:\n    tags: ['v*']")
        self.assertIn("\npermissions: {}\n", tag)
        self.assertEqual(re.findall(r"^      (\w+): (\w+)$", tag, re.M), [("actions", "write")])
        self.assertNotIn("secrets.", tag)
        self.assertNotIn("uses:", tag)
        self.assertEqual(tag.count("run: |"), 1)
        # The tag reaches the shell through env, checked before gh uses it.
        self.assertIn("          TAG: ${{ github.ref_name }}\n", tag)
        self.assertIn("          COMMIT: ${{ github.sha }}\n", tag)
        self.assertIn('[[ "$COMMIT" =~ ^[0-9a-f]{40}$ ]]', tag)
        self.assertLess(tag.index('[[ "$TAG" =~ ^v[0-9][0-9A-Za-z.-]{0,31}$ ]]'),
                        tag.index('gh workflow run release.yml --repo "$GITHUB_REPOSITORY" --ref main -f "tag=$TAG" -f "commit=$COMMIT"'))
        self.assertNotIn("${{", tag.split("run: |", 1)[1])
        # Every release builds once, on main; nothing else fills the caches.
        self.assertFalse((HOME / ".github/workflows/caches.yml").exists())

    def test_release_runs_on_main_with_the_key_only_in_signing(self):
        workflow = (HOME / ".github/workflows/release.yml").read_text(encoding="utf-8")
        trigger = workflow.split("\non:\n", 1)[1].split("\n\n", 1)[0]
        self.assertTrue(trigger.startswith("  workflow_dispatch:\n    inputs:\n      tag:\n"), trigger)
        self.assertNotIn("push:", trigger)
        gate, rest = workflow.split("\n  candidate:\n")
        caller, rest = rest.split("\n  signer:\n")
        signer, rest = rest.split("\n  sign_libraries:\n")
        libraries, rest = rest.split("\n  bundle:\n")
        bundle, rest = rest.split("\n  sign_windows:\n")
        sign_call, rest = rest.split("\n  finalize:\n")
        finalize, publish = rest.split("\n  publish:\n")
        build = shared_workflow("build").split("\njobs:\n")[1]
        windows = shared_workflow("sign").split("\njobs:\n")[1]
        # Only the gate decides whether anything runs; the other jobs need it.
        self.assertIn("    if: github.repository == 'Kiki-pinball/kiki' && github.ref == 'refs/heads/main'\n", gate)
        self.assertEqual(workflow.count("    if: github.repository"), 1)
        for job in (caller, build, signer, finalize):
            self.assertIn("    permissions:\n      contents: read\n", job)
            self.assertNotIn("KIKI_UPDATE_SIGNING_KEY", job)
            self.assertNotIn("environment:", job)
        # The signer job builds only the signer. Its one secret is the key that reads
        # the Gadget source while that repository is private, held by the checkout alone.
        self.assertEqual(re.findall(r"secrets\.\w+", signer), ["secrets.KIKI_GADGET_READ_KEY"])
        self.assertEqual(sorted(set(re.findall(r"secrets\.\w+", workflow))),
                         ["secrets.KIKI_GADGET_READ_KEY", "secrets.KIKI_GOOGLE_CLIENT_JSON",
                          "secrets.KIKI_UPDATE_SIGNING_KEY", "secrets.KIKI_VPX_PLUGIN_READ_KEY"])
        for step in (workflow + build + windows).split("\n      - "):
            if "ssh-key:" in step:
                self.assertRegex(step, r"^name: [^\n]+\n        uses: actions/checkout@")
                self.assertEqual(len(re.findall(r"secrets\.\w+", step)), 1)
                self.assertRegex(step, r"\n          ssh-key: \$\{\{ secrets\.KIKI_(GADGET|VPX_PLUGIN)_READ_KEY \}\}\n")
                self.assertNotIn("run:", step)
            if "actions/checkout@" in step:
                self.assertIn("persist-credentials: false", step)
        self.assertIn("-S gadget/tools/publisher", signer)
        self.assertIn("smoke_test.py", signer)
        self.assertNotIn("kiki_update_publisher", build)
        self.assertIn("    needs: [gate, candidate, signer, sign_windows, finalize, lite_linux, lite_intel, lite_apple]\n", publish)
        self.assertEqual(workflow.count("id-token:"), 2)
        self.assertIn("    needs: [gate, candidate, signer]\n", libraries)
        self.assertIn("uses: ./.github/workflows/windows-sign.yml", sign_call)
        self.assertIn("images: ${{ needs.candidate.outputs.images }}", libraries)
        self.assertIn("part: libraries", libraries)
        self.assertIn("tools/candidate.py --bundle", bundle)
        self.assertNotIn("id-token:", bundle)
        self.assertIn("part: gadget", sign_call)
        self.assertIn("images: ${{ needs.bundle.outputs.images }}", sign_call)
        self.assertNotIn("rehearsal:", sign_call)
        self.assertIn("    environment: release\n    permissions:\n      id-token: write\n    outputs:", windows)
        for forbidden in ("secrets.", "checkout@", "actions/cache", "github.token", "GH_TOKEN",
                          "files-folder", "continue-on-error", "python ", "windows-unsigned", "release-signer"):
            self.assertNotIn(forbidden, windows)
        self.assertEqual(set(re.findall(r"vars\.(AZURE_\w+)", windows)), {
            "AZURE_CLIENT_ID", "AZURE_TENANT_ID", "AZURE_SUBSCRIPTION_ID",
            "AZURE_SIGNING_ACCOUNT_NAME", "AZURE_SIGNING_PROFILE_NAME", "AZURE_SIGNING_ENDPOINT"})
        for required in ("azure/login@", "azure/artifact-signing-action@", "cache-dependencies: false",
                         "timestamp-digest: SHA256", "file-digest: SHA256", "TimeStamperCertificate",
                         "inputs.images", "Get-AuthenticodeSignature", "SignatureType"):
            self.assertIn(required, windows)
        self.assertLess(windows.index("Get-FileHash"), windows.index("azure/login@"))
        self.assertLess(windows.index("azure/login@"), windows.index("azure/artifact-signing-action@"))
        self.assertLess(windows.index("azure/artifact-signing-action@"), windows.index("TimeStamperCertificate"))
        self.assertLess(windows.index("TimeStamperCertificate"), windows.index("upload-artifact@"))
        self.assertIn("files: ${{ steps.inventory.outputs.paths }}", windows)
        self.assertIn("'libraries' { 'kiki-plugin.dll'; 'kiki_runtime.dll' }", windows)
        self.assertIn("'gadget' { 'kiki-gadget.exe' }", windows)
        self.assertIn("needs: [gate, candidate, sign_windows]", finalize)
        self.assertLess(finalize.index("tools/candidate.py --finalize"), finalize.index("candidate/candidate.json"))
        self.assertIn("needs.candidate.outputs.unsigned", finalize)
        self.assertIn("needs.sign_windows.outputs.signed", finalize)
        self.assertIn("needs.sign_windows.outputs.signed", publish)
        self.assertIn("needs.finalize.outputs.candidate", publish)
        self.assertIn('--signed-sha256 "$env:SIGNED_SHA256"', publish)
        for job in ("sign_windows", "finalize"):
            self.assertIn(f"needs.{job}.result == 'success' &&", publish)
        self.assertIn("    environment: release\n    permissions:\n      contents: write\n", publish)
        self.assertIn("      group: kiki-public-release\n      cancel-in-progress: false\n      queue: max\n", publish)
        self.assertIn("cache: false", signer)
        self.assertNotIn("actions/cache", signer)
        self.assertNotIn("download-artifact", signer)
        self.assertIn("test_publisher_sources.py", signer)
        steps = publish.split("\n      - ")
        signing = [step for step in steps if "secrets.KIKI_UPDATE_SIGNING_KEY" in step]
        self.assertEqual(len(signing), 1)
        self.assertNotIn("GH_TOKEN", signing[0])
        self.assertNotIn("github.token", signing[0])
        self.assertIn("release.py sign", signing[0])
        for step in steps:
            if "GH_TOKEN" in step:
                self.assertNotIn("SIGNING_KEY", step)
        self.assertIn("if: always()", publish)
        self.assertLess(build.index("release.py check-tag"), build.index("msys2_toolchain.sh"))
        # The publish job releases the commit the gate resolved, which both other jobs built.
        self.assertIn("          ref: ${{ needs.gate.outputs.commit }}\n", publish)
        self.assertIn("          RELEASE_TAG: ${{ needs.gate.outputs.tag }}\n", publish)
        self.assertIn('--home "$env:RELEASE_COMMIT"', publish)
        workflow += build + windows
        self.assertEqual(workflow.count("actions/upload-artifact@"), workflow.count("overwrite: true"))
        # Every action is pinned to a full commit.
        for line in workflow.splitlines():
            if "uses:" in line:
                self.assertRegex(line, r"uses: (?:\./\.github/workflows/windows-(?:build|sign)\.yml|[\w.-]+/[\w./-]+@[0-9a-f]{40}( #.*)?)$")
        # Only the big build uses caches: the toolchain's package files, which the install step
        # verifies, the compiler cache, which it restores before it builds, the plugin's archives,
        # which the plugin verifies, and the runtime SDK under the exact key of its inputs.
        self.assertEqual(workflow.count("actions/cache/"), 8)
        self.assertNotIn("restore-keys: runtime-sdk", workflow)
        self.assertEqual(workflow.count("restore-keys:"), 1)
        self.assertEqual(workflow.count("          key: ${{ steps.runtime.outputs.key }}\n"), 2)
        key = build.index("python -B tools/runtime_revision.py --key")
        self.assertLess(build.index("run: bash tools/msys2_toolchain.sh ccache\n"), key)
        self.assertLess(key, build.index("Restore the runtime SDK of this runtime revision"))
        # A restored SDK skips the build and is checked instead; a built one is saved.
        steps = {step.split("\n", 1)[0]: step for step in build.split("\n      - name: ")[1:]}
        self.assertIn("if: ${{ steps.sdk.outputs.cache-hit != 'true' }}",
                      steps["Build, test and stage the Kiki runtime SDK"])
        self.assertIn("bash build.sh", steps["Build, test and stage the Kiki runtime SDK"])
        self.assertIn("if: ${{ steps.sdk.outputs.cache-hit == 'true' }}", steps["Check the runtime SDK of an earlier run"])
        self.assertIn("tools/runtime_revision.py --check-sdk build/sdk --machine", steps["Check the runtime SDK of an earlier run"])
        # The building run records its entry; the key's recipe includes this workflow file as main has it.
        self.assertIn("--record build/runtime-record.json", steps["Build, test and stage the Kiki runtime SDK"])
        self.assertEqual(workflow.count("            build/runtime-record.json\n"), 2)
        self.assertIn("WORKFLOW_SHA256: ${{ inputs.workflow }}", steps["Name the runtime SDK of this commit"])
        self.assertIn("workflow=$(cat .github/workflows/release.yml .github/workflows/windows-build.yml | sha256sum | cut -d' ' -f1)", gate)
        # rebuild ignores the stored runtime and stores nothing.
        self.assertIn("if: ${{ !inputs.rehearsal && !inputs.rebuild }}", steps["Restore the runtime SDK of this runtime revision"])
        self.assertIn("&& !inputs.rebuild && !inputs.rehearsal", steps["Save the runtime SDK of this runtime revision"])
        # Native steps use the pinned toolchain where setup-msys2 put it, never a preinstalled MSYS2.
        self.assertNotIn("C:\\msys64", workflow)
        self.assertIn("MSYS2_LOCATION: ${{ steps.msys2.outputs.msys2-location }}",
                      steps["Test Gadget outside the MSYS shell and verify the candidate"])
        # A run without an FFmpeg folder in the compiler cache still decides whether to save it.
        stats = steps["Show what the compiler cache answered"]
        self.assertLess(build.index("key: compiler-cache-candidate-"), build.index("ccache --zero-stats"))
        self.assertLess(build.index("ccache --zero-stats"), build.index("bash build.sh"))
        self.assertIn('tee -a "$GITHUB_STEP_SUMMARY"', stats)
        self.assertIn('ccache --show-stats', stats)
        self.assertIn('if [[ -d "$ffmpeg" ]]; then', stats)
        self.assertIn("-print -quit", stats)
        self.assertNotIn("| head", stats)
        # The compiler cache is saved only when the run added to it.
        self.assertIn("if: ${{ !inputs.rehearsal && !cancelled() && steps.ccache.outputs.save == 'true' }}", steps["Save the compiler cache"])
        self.assertNotIn("actions/cache", signer)
        packages = build.index("key: toolchain-packages-candidate-${{ hashFiles('tools/msys2_toolchain.sh') }}")
        install = build.index("run: bash tools/msys2_toolchain.sh ccache\n")
        self.assertLess(packages, install)
        self.assertIn("KIKI_TOOLCHAIN_PACKAGES: ${{ runner.temp }}/toolchain-packages\n", build[packages:install])
        compiler = build.index("key: compiler-cache-candidate-")
        self.assertLess(install, compiler)
        self.assertLess(compiler, build.index("bash build.sh"))
        self.assertLess(build.index("build/package/kiki-gadget.exe --check-release-config"), build.rindex("actions/cache/save@"))
        self.assertIn("run: bash tools/msys2_toolchain.sh ccache\n", build)
        self.assertIn("run: bash tools/msys2_toolchain.sh\n", signer)
        self.assertNotIn("ccache", signer)
        self.assertNotIn("COMPILER_LAUNCHER", signer)

    def test_record_writes_both_sibling_heads_only_for_clean_release_sources(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "release.lock.json"
            path.write_bytes(release_lock.LOCK.read_bytes())
            args = ["--lock", str(path), "--record"]
            original = path.read_bytes()
            with patch("check_launch.checkout", side_effect=["1" * 40, "2" * 40]), \
                    patch("check_launch.git", side_effect=["", " M test.cpp"]), \
                    self.assertRaisesRegex(SystemExit, "kiki-gadget"):
                release_lock.main(args)
            self.assertEqual(path.read_bytes(), original)
            with patch("check_launch.checkout", side_effect=["1" * 40, "2" * 40]), \
                    patch("check_launch.git", return_value=""), contextlib.redirect_stdout(io.StringIO()):
                release_lock.main(args)
            self.assertEqual(release_lock.load(path), {**json.loads(original), "repositories": {
                "kiki-vpx-plugin": "1" * 40, "kiki-gadget": "2" * 40}})

    def test_rejections(self):
        text = (HOME / "release.lock.json").read_text(encoding="utf-8")
        plugin = json.loads(text)["repositories"]["kiki-vpx-plugin"]

        def changed(edit):
            value = json.loads(text)
            edit(value)
            return json.dumps(value)

        cases = {
            "missing repository": changed(lambda v: v["repositories"].pop("kiki-gadget")),
            "unknown repository": changed(lambda v: v["repositories"].update({"other": plugin})),
            "engine revision": changed(lambda v: v["repositories"].update({"kiki": plugin})),
            "short revision": changed(lambda v: v["repositories"].update({"kiki-gadget": plugin[:39]})),
            "abbreviated revision": changed(lambda v: v["repositories"].update({"kiki-gadget": plugin[:12]})),
            "uppercase revision": changed(lambda v: v["repositories"].update({"kiki-gadget": plugin.upper()})),
            "branch revision": changed(lambda v: v["repositories"].update({"kiki-gadget": "main"})),
            "trailing newline": changed(lambda v: v["repositories"].update({"kiki-gadget": plugin + "\n"})),
            "number revision": changed(lambda v: v["repositories"].update({"kiki-gadget": 1})),
            "edition": changed(lambda v: v.update({"edition": "private"})),
            "missing minimum": changed(lambda v: v.pop("minimum_gadget_version")),
            "minimum with empty suffix": changed(lambda v: v.update({"minimum_gadget_version": "0.294-"})),
            "minimum with build metadata": changed(lambda v: v.update({"minimum_gadget_version": "0.294+1"})),
            "minimum too long": changed(lambda v: v.update({"minimum_gadget_version": "0.294-" + "a" * 27})),
            "minimum with leading zero": changed(lambda v: v.update({"minimum_gadget_version": "0.0294.01"})),
            "minimum as number": changed(lambda v: v.update({"minimum_gadget_version": 0.294})),
            "minimum with prefix": changed(lambda v: v.update({"minimum_gadget_version": "v0.294"})),
            "extra field": changed(lambda v: v.update({"systems": {}})),
            "repositories list": changed(lambda v: v.update({"repositories": [plugin]})),
            "duplicate key": text.replace('"edition": "public",', '"edition": "public",\n  "edition": "public",', 1),
            "not an object": "[]",
        }
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "release.lock.json"
            path.write_text(text)
            self.assertEqual(release_lock.load(path), json.loads(text))
            for case, body in cases.items():
                self.assertNotEqual(body, text, case)
                path.write_text(body)
                with self.subTest(case), self.assertRaises(ValueError):
                    release_lock.load(path)
            with self.assertRaises(SystemExit):
                release_lock.main(["--lock", str(path)])
            path.write_text(text)
            target = Path(temp) / "env"
            with contextlib.redirect_stdout(io.StringIO()):
                release_lock.main(["--lock", str(path), "--github-env", str(target)])
            self.assertEqual(target.read_text(), "".join(
                f"{name}={value}\n" for name, value in release_lock.variables(json.loads(text)).items()))


if __name__ == "__main__":
    unittest.main()
