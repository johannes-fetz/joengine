#!/usr/bin/env python3
"""Regression tests of the Jo Engine with Mednafen (see tests/README.md).

  run_tests.py              quick: builds (layer 0), checks of the test ROM (layers 1 and 2)
  run_tests.py --full       + build variants, the scenes of the test ROM (golden images), the measures (perf and RAM
                            budgets), the samples run in Mednafen (golden images and sound)
  run_tests.py --approve --why "the sky is darker"   record the current results as the references (tests/golden) with the
                            reason of the change, to commit
  run_tests.py --only shooter   + the checks of that sample (config.json "samples.checks"), also in the quick mode
  run_tests.py --step cubes_40  only these steps of the test ROM (--list-steps: their names)
  run_tests.py --compare HEAD   the engine of a commit (or of a directory) against the one of the working tree
"""

import argparse
import contextlib
import fnmatch
import glob
import hashlib
import io
import json
import multiprocessing
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from harness import barcode, build, emulator, glitch, media  # noqa: E402
from harness.report import FAIL, NEW, PASS, SKIP, WARN, Results, describe_registers  # noqa: E402

TESTS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TESTS_DIR)
GOLDEN = os.path.join(TESTS_DIR, "golden")
FPS = 59.92     # NTSC frames per second of Mednafen (the sound: 801 samples per frame at 48 kHz)


def load_json(path, default):
    try:
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def save_json(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=1, sort_keys=True)
        f.write("\n")


# Seconds a Mednafen may take, for a parallel run (each one gets less of the computer)
PARALLEL_TIMEOUT = 3
# --compare: the measures that differ less than this are the same (percent, ticks)
SAME_PERCENT = 1.0
SAME_TICKS = 16


def origin():
    """The date and the last commit, kept with a reference."""
    try:
        commit = subprocess.run(["git", "-C", REPO, "rev-parse", "--short", "HEAD"], stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL).stdout.decode().strip()
    except OSError:
        commit = ""
    return {"date": time.strftime("%Y-%m-%d"), "commit": commit or "no commit"}


def list_steps():
    """The names of the steps of the test ROM (the anti-glitch views: g_...)."""
    names = []
    for path in sorted(glob.glob(os.path.join(TESTS_DIR, "rom", "*.c"))):
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            names += re.findall(r'JT_STEP_(?:RUN|SCENE|BENCH), *"([^"]+)"', f.read())
    return sorted(set(names)) + sorted(glitch.read_views()[1])


class Run:
    def __init__(self, args, clean=True):
        self.args = args
        self.full = args.full or args.approve or bool(args.step)
        self.config = load_json(os.path.join(TESTS_DIR, "config.json"), {})
        self.tol = self.config.get("tolerances", {})
        self.work = os.path.abspath(args.work or os.path.join(TESTS_DIR, "_work"))
        os.makedirs(self.work, exist_ok=True)
        self.results = Results(os.path.join(self.work, "report"), clean)
        self.toolchain = build.Toolchain(REPO, args.compiler_dir)
        self.values_path = os.path.join(GOLDEN, "rom_values.json")
        self.budgets_path = os.path.join(GOLDEN, "budgets.json")
        self.values = load_json(self.values_path, {})
        self.budgets = load_json(self.budgets_path, {})
        self.reasons_path = os.path.join(GOLDEN, "reasons.json")
        self.reasons = load_json(self.reasons_path, {})
        self.approved = 0
        # (the view of the master CPU is needed by the check of the same view drawn by the slave CPU)
        self.steps = [s[:-len("_slave")] if s.endswith("_slave") else s for s in args.step] if args.step else None

    def selected(self, name):
        return not self.args.only or any(fnmatch.fnmatch(name.lower(), "*%s*" % p.lower()) for p in self.args.only)

    def approve(self, what, keys=None):
        """keys: the references changed (by default: what), each one keeps the reason, the date and the commit."""
        self.approved += 1
        for key in keys or [what]:
            self.reasons[key] = dict(self.args.origin, why=self.args.why)
        print("         approved: %s" % what)

    def reason(self, key):
        """Why a reference is what it is: the lines to show with a difference."""
        r = self.reasons.get(key)
        return ["reference of %s (%s): %s" % (r["date"], r["commit"], r["why"])] if r else []

    # Layer 0: builds

    def build_jobs(self):
        rom_cfg = self.config["rom"]
        jobs = []
        variants = rom_cfg["variants"]
        # (the build only variants: every module of the engine compiled, in debug and in release)
        names = list(variants) if self.full and (not self.steps or self.args.only) else rom_cfg.get("quick_variants", list(variants)[:1]) + ([] if self.steps else rom_cfg.get("build_only", []))
        for v in names:
            if self.selected("rom " + v) or self.selected("rom"):
                jobs.append(build.BuildJob("test rom", v, os.path.join(TESTS_DIR, "rom"), os.path.join(self.work, "build", "rom", v),
                                           variants[v], rom=(rom_cfg["modules"], rom_cfg["sources"]), steps=self.steps))
        samples_cfg = self.config.get("samples", {})
        samples_dir = os.path.join(REPO, samples_cfg.get("dir", "Samples"))
        skip = set(samples_cfg.get("skip", []))
        sample_variants = {"default": {}}
        if self.full:
            sample_variants.update(samples_cfg.get("full_variants", {}))
        if os.path.isdir(samples_dir) and not self.args.rom_only and not self.steps:
            for name in build.find_samples(samples_dir):
                if name in skip or not self.selected(name):
                    continue
                for v, variables in sample_variants.items():
                    jobs.append(build.BuildJob(name, v, os.path.join(samples_dir, name),
                                               os.path.join(self.work, "build", build.slug(name), v), variables))
                # (the checks of the sample: in the full mode, or when --only names it)
                if self.full or self.args.only:
                    for check in samples_cfg.get("checks", {}).get(name, []):
                        v = "check " + check["name"]
                        jobs.append(build.BuildJob(name, v, os.path.join(samples_dir, name),
                                                   os.path.join(self.work, "build", build.slug(name), build.slug(v)),
                                                   check.get("variables", {})))
        return jobs

    def run_builds(self, jobs):
        print("\n[0] Builds (%d, %d in parallel)" % (len(jobs), self.args.jobs))
        problem = self.toolchain.check()
        if problem:
            self.results.add("0 build", "toolchain", FAIL, problem)
            return
        start = time.time()

        def done(job):
            if job.ok:
                msg = "%.0f s" % job.seconds + (", %d warnings" % len(job.warnings) if job.warnings else "")
                self.results.add("0 build", job.key, WARN if job.warnings and job.name == "test rom" else PASS, msg,
                                 details=job.warnings[:20], quiet=not job.warnings or job.name != "test rom")
            else:
                self.results.add("0 build", job.key, FAIL, job.message, details=["log: %s" % job.log])

        build.run_jobs(jobs, self.toolchain, self.args.jobs, done)
        ok = sum(1 for j in jobs if j.ok)
        print("  %d/%d built in %.0f s" % (ok, len(jobs), time.time() - start))

    def check_sizes(self, jobs):
        """Layer 5: the sizes of the programs (code, data, RAM)."""
        tol = self.tol.get("size_percent", 2.0)
        sizes = self.budgets.setdefault("sizes", {})
        # (absolute limits of config.json: the program of JO_MINIMAL = 1 must stay much smaller than the default engine)
        limits = self.config.get("samples", {}).get("max_bin_size", {})
        for job in jobs:
            limit = limits.get(job.name)
            if job.ok and limit is not None and "bin" in job.sizes:
                self.results.add("5 size", "%s [%s] limit" % (job.name, job.variant), FAIL if job.sizes["bin"] > limit else PASS,
                                 "%d bytes, at most %d" % (job.sizes["bin"], limit), quiet=job.sizes["bin"] <= limit)
            if job.ok and job.sizes.get("hot_moved"):
                self.results.add("5 size", "%s [%s] cache" % (job.name, job.variant), FAIL,
                                 "%d functions of the 3D pushed away from their place in the cache (JO_3D_HOT_OFFSET in 3d.c)" % job.sizes["hot_moved"])
            if not job.ok or job.variant != "default" and job.name != "test rom":
                continue
            key = "%s [%s]" % (job.name, job.variant)
            ref = sizes.get(key)
            current = {k: v for k, v in job.sizes.items() if k in ("text", "rodata", "data", "bss", "bin")}
            if self.args.approve:
                if ref != current:
                    sizes[key] = current
                    self.approve("sizes of %s" % key)
                continue
            if ref is None:
                self.results.add("5 size", key, NEW, "no reference", quiet=True)
                continue
            grown = ["%s %d -> %d (%+.1f %%)" % (k, ref[k], v, 100.0 * (v - ref[k]) / max(1, ref[k]))
                     for k, v in current.items() if k in ref and v > ref[k] * (1 + tol / 100.0) and v - ref[k] > 64]
            if grown:
                self.results.add("5 size", key, FAIL if self.full else WARN, "bigger than the reference",
                                 details=grown + self.reason("sizes of %s" % key))
            else:
                self.results.add("5 size", key, PASS, "", quiet=True)

    # Layers 1 to 5: the test ROM

    def record_rom(self, med, job, stop=None):
        """Run the test ROM in Mednafen until stop(result) is true, None: its last step."""
        movie = os.path.join(self.work, "run", "%s.mov" % build.slug(os.path.relpath(job.out_dir, os.path.join(self.work, "build"))))
        os.makedirs(os.path.dirname(movie), exist_ok=True)
        timeout = self.config["rom"].get("timeout_quick" if stop else "timeout_full", 120 if stop else 300)

        def end(r):
            return r.collector.end_frame is not None and r.frames > r.collector.end_frame + 2
        return med.run(job.cue, movie, stop or end, timeout * PARALLEL_TIMEOUT)

    def run_rom(self, med, job):
        variant = job.variant
        print("\n[1-2] Test ROM %s%s" % (variant, " (steps: %s)" % ", ".join(self.steps) if self.steps else
                                         " (scenes, measures)" if self.full else ""))

        def quick(r):
            return r.collector.stage_complete(0)
        result = self.record_rom(med, job, None if self.full else quick)
        layer = "1-2 rom"
        name = "rom %s" % variant
        report = result.collector.report(0)
        if report is None:
            last = self.save_frame(result, result.frames - 1, "rom/%s/last_frame.png" % variant)
            self.results.add(layer, name, FAIL, "no report from the ROM after %.0f s (%d frames): crash or jo_core_error()?"
                             % (result.seconds, result.frames), details=result.log.splitlines()[-8:], images=last)
            return
        failed = ["%s: %s (line %d): %d, expected %d" % (f["group"], f["text"], f["line"], f["actual"], f["expected"])
                  for f in report["failed"]]
        status = FAIL if report["failures"] or report["infos"] else PASS
        self.results.add(layer, name + " checks", status, "%d checks, %d failed" % (report["checks"], report["failures"]),
                         details=failed + report["infos"])
        self.check_values(variant, report)
        # The anti-glitch views of the 3D (absolute checks, no reference: see harness/glitch.py): the quick ones only in
        # the quick mode (shown before the report of the checks)
        hires = int(self.config["rom"]["variants"].get(variant, {}).get("JO_SCREEN_WIDTH", 320)) > 352
        # (the variants of the long fuzz don't show the views, see t_glitch_steps())
        fuzz = "T_FUZZ_LONG" in self.config["rom"]["variants"].get(variant, {})
        views = not self.steps or any(m[0].startswith("g_") for m in result.collector.markers)
        if views and not hires and not fuzz and (self.selected("glitch") or self.selected("rom " + variant)):
            start = time.time()
            glitch.run_checks(self, variant, result, self.results, not self.full)
            print("  (anti-glitch views checked in %.0f s)" % (time.time() - start))
        if not self.full:
            return
        # (the errors of the engine during the anti-glitch views: their report, stage 2)
        errors = result.collector.report(2)
        if errors is not None and (errors["failures"] or errors["infos"]):
            self.results.add(glitch.LAYER, "glitch %s engine errors" % variant, FAIL, "%d errors of the engine during the views"
                             % errors["failures"], details=["%s: %s" % (f["group"], f["text"]) for f in errors["failed"]] +
                             errors["infos"])
        perf = result.collector.report(1)
        if perf is None:
            self.results.add("5 perf", name, FAIL, "no measures (stage 1)")
        else:
            self.check_metrics("rom:%s" % variant, perf["metrics"])
        self.check_scenes(variant, result)
        if result.collector.end_frame is None:
            last = self.save_frame(result, result.frames - 1, "rom/%s/last_frame.png" % variant)
            self.results.add("3 image", name, FAIL, "the ROM did not reach its end (%d frames)" % result.frames, images=last)

    def check_values(self, variant, report):
        golden = self.values.setdefault(variant, {})
        current = dict(("value:" + k, v) for k, v in report["values"].items())
        current.update(("blob:" + k, v) for k, v in report["blobs"].items())
        if self.args.approve:
            if golden != current:
                changed = [k for k in sorted(set(golden) | set(current)) if golden.get(k) != current.get(k)]
                self.values[variant] = current
                self.approve("values of the ROM %s" % variant, ["%s %s" % (variant, k) for k in changed])
            return
        if not golden:
            self.results.add("1-2 rom", "rom %s values" % variant, NEW, "%d values, no reference" % len(current))
            return
        details = []
        for k in sorted(set(current) if self.steps else set(golden) | set(current)):
            a, b = golden.get(k), current.get(k)
            if a == b:
                continue
            if a is None:
                details.append("%s: new (%s)" % (k, b))
            elif b is None:
                details.append("%s: missing" % k)
            elif k.startswith("blob:"):
                details.append("%s: %s, reference %s" % (k[5:], describe_registers(b), describe_registers(a)))
            else:
                details.append("%s: %d, reference %d (0x%08X / 0x%08X)" % (k[6:], b, a, b, a))
            details += ["  " + line for line in self.reason("%s %s" % (variant, k))]
        count = sum(1 for d in details if not d.startswith("  "))
        self.results.add("1-2 rom", "rom %s values" % variant, FAIL if details else PASS,
                         "%d values%s" % (len(current), ", %d different" % count if details else ""), details=details)

    def check_metrics(self, key, metrics):
        tol_perf = self.tol.get("perf_percent", 5.0)
        tol_ram = self.tol.get("ram_percent", 5.0)
        ref = self.budgets.setdefault(key, {})
        if self.args.approve:
            if ref != metrics:
                self.budgets[key] = dict(metrics)
                self.approve("measures of %s" % key)
            return
        if not ref:
            self.results.add("5 perf", key, NEW, "%d measures, no reference" % len(metrics))
            return
        worse = []
        better = []
        for k, v in sorted(metrics.items()):
            r = ref.get(k)
            if r is None:
                continue
            tol = tol_ram if k.startswith("ram.") else tol_perf
            limit = r * (1 + tol / 100.0) + (1 if k.startswith("ram.") else 16)
            if v > limit:
                worse.append("%s: %d, reference %d (%+.1f %%)" % (k, v, r, 100.0 * (v - r) / max(1, r)))
            elif v < r * (1 - tol / 100.0) - 16:
                better.append("%s: %d, reference %d (%+.1f %%)" % (k, v, r, 100.0 * (v - r) / max(1, r)))
        missing = [] if self.steps else sorted(set(ref) - set(metrics))
        details = worse + ["missing: %s" % ", ".join(missing)] * bool(missing) + ["better: " + b for b in better]
        details += self.reason("measures of %s" % key) if worse or missing else []
        status = FAIL if worse or missing else PASS
        self.results.add("5 perf", key, status, "%d measures%s" % (len(metrics), ", %d worse" % len(worse) if worse else "")
                         + (", %d better (--approve to keep them)" % len(better) if better else ""), details=details)

    def check_scenes(self, variant, result):
        golden_dir = os.path.join(GOLDEN, "rom", variant)
        seen = set()
        for scene, last, offset in result.collector.markers:
            # (the anti-glitch views: checked by harness/glitch.py, no golden image)
            if scene.startswith("g_"):
                continue
            seen.add(scene)
            self.check_image("3 image", "rom %s %s" % (variant, scene), result, last + offset,
                             os.path.join(golden_dir, "%s.png" % scene), "rom/%s/%s" % (variant, scene))
        if os.path.isdir(golden_dir) and not self.steps:
            for f in sorted(os.listdir(golden_dir)):
                if f.endswith(".png") and f[:-4] not in seen:
                    self.results.add("3 image", "rom %s %s" % (variant, f[:-4]), FAIL, "scene not shown by the ROM")

    # Images

    def save_frame(self, result, index, rel):
        if index < 0 or index >= result.reader.count():
            return []
        path = self.results.image_path(rel)
        media.write_png(path, result.reader.frame(index))
        return [("frame %d" % index, path)]

    def find_shift(self, result, golden, index, max_shift):
        """The frame equal to the reference near the frame index (the same pictures sooner or later: the timing changed)."""
        for d in sorted(range(-max_shift, max_shift + 1), key=abs):
            i = index + d
            if d and 0 <= i < result.reader.count():
                frame = result.reader.frame(i)
                if frame.data == golden.data:
                    return d
        return None

    def check_image(self, layer, name, result, index, golden_path, rel, max_shift=0):
        if index >= result.reader.count():
            self.results.add(layer, name, FAIL, "frame %d not recorded (%d frames)" % (index, result.reader.count()))
            return
        image = result.reader.frame(index)
        actual_path = self.results.image_path(rel + ".png")
        media.write_png(actual_path, image)
        if self.args.approve:
            same = os.path.exists(golden_path) and media.compare_images(media.read_png(golden_path), image, 0)[0] == 0
            if not same:
                media.write_png(golden_path, image)
                self.approve(os.path.relpath(golden_path, TESTS_DIR).replace("\\", "/"))
            return
        if not os.path.exists(golden_path):
            colors, _ = media.image_stats(image)
            self.results.add(layer, name, WARN if colors <= 1 else NEW, "no reference" + (", uniform picture" if colors <= 1 else ""),
                             images=[("frame %d" % index, actual_path)])
            return
        golden = media.read_png(golden_path)
        threshold = self.tol.get("image_threshold", 24)
        count, diff = media.compare_images(golden, image, threshold)
        allowed = self.tol.get("image_max_pixels_percent", 0.05) * image.width * image.height / 100.0
        if count == 0:
            self.results.add(layer, name, PASS, "identical", quiet=True)
            return
        shift = self.find_shift(result, golden, index, max_shift) if max_shift else None
        if shift is not None:
            self.results.add(layer, name, WARN, "the same picture %d frames %s: the timing changed (--approve if intended)"
                             % (abs(shift), "later" if shift > 0 else "sooner"))
            return
        images = [("reference", golden_path), ("frame %d" % index, actual_path)]
        if diff is not None:
            diff_path = self.results.image_path(rel + ".diff.png")
            media.write_png(diff_path, diff)
            images.append(("%d pixels different" % count, diff_path))
        self.results.add(layer, name, FAIL if count > allowed else PASS,
                         "%d pixels different (%.3f %%)" % (count, 100.0 * count / (image.width * image.height)),
                         details=self.reason(os.path.relpath(golden_path, TESTS_DIR).replace("\\", "/")), images=images)

    # Layer 6: the samples

    def run_sample(self, med, job):
        boot = self.config.get("samples", {}).get("boot", {})
        per_sample = boot.get("per_sample", {}).get(job.name, {})
        frames = per_sample.get("frames", boot.get("frames", [1500]))
        last = max(frames)
        sound = not self.args.no_audio and per_sample.get("audio", True)
        slug = build.slug(job.name)
        movie = os.path.join(self.work, "run", "%s.mov" % slug)
        wav = os.path.join(self.work, "run", "%s.wav" % slug) if sound else None
        timeout = last / FPS * 3 + 40
        shift = boot.get("max_shift_frames", 30)
        result = med.run(job.cue, movie, lambda r: r.frames > last + shift + 2, timeout, sound=sound, wav=wav, decode_barcodes=False)
        layer = "6 sample"
        if result.frames <= last:
            images = self.save_frame(result, result.frames - 1, "samples/%s/last_frame.png" % slug)
            self.results.add(layer, job.name, FAIL, "Mednafen stopped at frame %d (%s)" %
                             (result.frames, "timeout" if result.timed_out else "exited"), details=result.log.splitlines()[-8:],
                             images=images)
        for f in frames:
            self.check_image(layer, "%s frame %d" % (job.name, f), result, f,
                             os.path.join(GOLDEN, "samples", slug, "frame_%05d.png" % f), "samples/%s/frame_%05d" % (slug, f),
                             max_shift=shift)
        if sound and wav:
            self.check_audio(job.name, slug, wav, last, shift)

    # Layer 7: the checks of the samples (config.json "samples.checks")

    @staticmethod
    def verdict_of(image):
        """The verdict shown by a check of a sample: the whole screen green (PASS) or red (FAIL), None: not yet. (A pixel
        of 16: most of the screen of that color, the text of the summary and the sprites on it)"""
        green = red = total = 0
        data = image.data
        for y in range(0, image.height, 4):
            for i in range(y * image.width * 3, (y + 1) * image.width * 3, 12):
                r, g, b = data[i], data[i + 1], data[i + 2]
                total += 1
                if g > 192 and r < 64 and b < 64:
                    green += 1
                elif r > 192 and g < 64 and b < 64:
                    red += 1
        if green * 10 > total * 7:
            return PASS
        if red * 10 > total * 7:
            return FAIL
        return None

    def run_check(self, med, job):
        name = job.variant[len("check "):]
        check = next(c for c in self.config["samples"]["checks"][job.name] if c["name"] == name)
        last = check.get("max_frames", 3000)
        movie = os.path.join(self.work, "run", "%s.mov" % build.slug(job.name + " " + job.variant))
        state = {"seen": 0, "verdict": None, "frame": None}

        def stop(r):
            # (the last frame only, read once per call: the verdict stays on the screen)
            if r.frames > max(state["seen"], check.get("first_frame", 0)):
                state["seen"] = r.frames
                verdict = self.verdict_of(r.reader.frame(r.frames - 1))
                if verdict is not None:
                    state["verdict"], state["frame"] = verdict, r.frames - 1
                    return True
            return r.frames > last

        result = med.run(job.cue, movie, stop, last / FPS * 3 + 60, decode_barcodes=False)
        layer = "7 check"
        key = "%s: %s" % (job.name, name)
        if state["verdict"] is None:
            images = self.save_frame(result, result.frames - 1, "checks/%s/last_frame.png" % build.slug(key))
            self.results.add(layer, key, FAIL, "no verdict after %d frames (%s)" % (result.frames, "timeout" if result.timed_out
                             else "exited" if result.exited else "too long"), details=result.log.splitlines()[-8:], images=images)
            return
        images = self.save_frame(result, state["frame"], "checks/%s/verdict.png" % build.slug(key))
        self.results.add(layer, key, state["verdict"], "%s at frame %d (the counts on the picture)" % (
                         "passed" if state["verdict"] == PASS else "failed", state["frame"]), details=[check.get("what", "")],
                         images=images)

    # --compare: 2 engines, without the references

    def compare_engine(self, before):
        """The engine to compare with: a directory (an engine, or a repository), else a commit of this repository."""
        if os.path.isdir(before):
            inside = os.path.join(before, "jo_engine")
            return os.path.abspath(inside if os.path.isdir(inside) else before)
        out = os.path.join(self.work, "compare_engine")
        archive = subprocess.run(["git", "-C", REPO, "archive", "--format=tar", before, "jo_engine"], stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE)
        if archive.returncode:
            raise ValueError("not a directory, not a commit: %s (%s)" % (before, archive.stderr.decode(errors="replace").strip()))
        shutil.rmtree(out, ignore_errors=True)
        with tarfile.open(fileobj=io.BytesIO(archive.stdout)) as tar:
            # (the filter: Python 3.12 and later, a warning without it)
            if hasattr(tarfile, "data_filter"):
                tar.extractall(out, filter="data")
            else:
                tar.extractall(out)
        return os.path.join(out, "jo_engine")

    def compare_jobs(self, before):
        """The builds of the 2 engines, side by side: [(before, after)]."""
        rom_cfg = self.config["rom"]
        variants = rom_cfg["variants"]
        names = [v for v in variants if v not in rom_cfg.get("build_only", [])]
        if self.args.only:
            names = [v for v in names if self.selected("rom " + v)]
        elif not self.args.full:
            names = rom_cfg.get("quick_variants", names[:1])
        sides = [("before", build.Toolchain(REPO, self.args.compiler_dir, before)), ("after", self.toolchain)]
        return [tuple(build.BuildJob("test rom", v, os.path.join(TESTS_DIR, "rom"),
                                     os.path.join(self.work, "build", "compare", side, v), variants[v],
                                     rom=(rom_cfg["modules"], rom_cfg["sources"]), steps=self.steps, toolchain=toolchain)
                      for side, toolchain in sides) for v in names]

    def compare_key(self, job, exe):
        """All that decides the result of a side of a comparison: its engine, the test ROM, the harness, the compiler."""
        key = hashlib.sha1(repr((job.variant, job.variables, job.rom, job.steps, bool(self.args.full), exe,
                                 self.toolchain.compiler_dir)).encode())
        common = os.path.join(self.toolchain.compiler_dir, "COMMON")
        for root in (job.toolchain.engine_dir, os.path.join(TESTS_DIR, "rom"), os.path.join(TESTS_DIR, "harness"), common):
            for directory, names, files in os.walk(root):
                names.sort()
                for name in sorted(files):
                    if name in ("jo_options.txt", "game.iso") or name.endswith((".o", ".pyc")):
                        continue
                    path = os.path.join(directory, name)
                    with open(path, "rb") as f:
                        # (the same text from Git, LF, and in the working tree, CRLF)
                        key.update(os.path.relpath(path, root).encode() + hashlib.sha1(f.read().replace(b"\r\n", b"\n")).digest())
        return os.path.join(self.work, "compare_cache", key.hexdigest())

    def load_side(self, directory):
        """(sizes, result) of a side measured before, None if it was not."""
        kept = load_json(os.path.join(directory, "result.json"), None)
        if kept is None:
            return None
        kept["result"]["files"] = {k: os.path.join(directory, v) for k, v in kept["result"]["files"].items()}
        return kept["sizes"], kept["result"]

    def save_side(self, directory, sizes, result):
        if not result or not result["complete"]:
            return
        os.makedirs(directory, exist_ok=True)
        for scene, path in result["files"].items():
            shutil.copy2(path, os.path.join(directory, scene + ".png"))
        save_json(os.path.join(directory, "result.json"),
                  {"sizes": sizes, "result": dict(result, files={k: k + ".png" for k in result["files"]})})

    def collect_rom(self, med, job):
        """What a side of a comparison shows: nothing here depends on the references."""
        def scenes_seen(r):
            # (the long part, the anti-glitch views after the scenes: with --full or --step)
            scenes = [m for m in r.collector.markers if not m[0].startswith("g_")]
            return bool(scenes) and r.collector.markers[-1][0].startswith("g_") and r.collector.stage_complete(1)
        everything = self.args.full or self.steps
        result = self.record_rom(med, job, None if everything else scenes_seen)
        if not everything and result.collector.markers and result.collector.markers[-1][0].startswith("g_"):
            # (the view that stopped the run is not whole)
            result.collector.markers.pop()
        side = os.path.basename(os.path.dirname(job.out_dir))
        report = result.collector.report(0)
        out = {"complete": report is not None, "problems": {}, "values": {}, "metrics": {}, "pictures": {}, "files": {}, "checks": 0,
               "seconds": result.seconds}
        if report is None:
            return out
        out["checks"] = report["checks"]
        reports = [report] + [r for r in (result.collector.report(1), result.collector.report(2)) if r]
        for r in reports:
            for f in r["failed"]:
                out["problems"]["%s: %s" % (f["group"], f["text"])] = "%d, expected %d" % (f["actual"], f["expected"])
            for info in r["infos"]:
                out["problems"][info] = ""
            out["metrics"].update(r["metrics"])
        out["values"].update(report["values"])
        out["values"].update(report["blobs"])
        for scene, last, offset in result.collector.markers:
            if scene.startswith("g_") or last + offset >= result.reader.count():
                continue
            path = self.results.image_path("compare/%s/%s/%s.png" % (job.variant, scene, side))
            media.write_png(path, result.reader.frame(last + offset))
            out["files"][scene] = path
        hires = int(job.variables.get("JO_SCREEN_WIDTH", 320)) > 352
        if not hires and "T_FUZZ_LONG" not in job.variables and any(m[0].startswith("g_") for m in result.collector.markers):
            views = Results(os.path.join(self.work, "report"), clean=False)
            with contextlib.redirect_stdout(io.StringIO()):
                out["pictures"] = glitch.run_checks(self, "%s %s" % (side, job.variant), result, views, not everything)
            for item in views.items:
                if item["status"] == FAIL and not item["name"].endswith(" summary"):
                    out["problems"]["view %s" % item["name"].split()[-1]] = item["message"]
        return out

    def compare_sizes(self, variant, old, new):
        lines = ["%s %d -> %d (%+d)" % (k, old[k], new[k], new[k] - old[k])
                 for k in ("text", "rodata", "data", "bss", "bin") if k in old and k in new and new[k] != old[k]]
        self.results.add("compare", "%s sizes" % variant, WARN if lines else PASS,
                         "%d different" % len(lines) if lines else "the same", details=lines)

    def compare_rom(self, variant, old, new):
        name = "%s %%s" % variant
        add = self.results.add
        if not old["complete"] or not new["complete"]:
            add("compare", name % "run", FAIL, "no report from the ROM (%s): crash?" %
                " and ".join(side for side, r in (("before", old), ("after", new)) if not r["complete"]))
            return
        broken = ["%s: %s" % (k, v) for k, v in sorted(new["problems"].items()) if k not in old["problems"]]
        fixed = ["fixed: %s" % k for k in sorted(old["problems"]) if k not in new["problems"]]
        add("compare", name % "checks", FAIL if broken else WARN if fixed else PASS, "%d checks, %d broken, %d fixed, %d failed in both"
            % (new["checks"], len(broken), len(fixed), len(new["problems"]) - len(broken)), details=broken + fixed)
        keys = sorted(set(old["values"]) | set(new["values"]))
        lines = ["%s: %s -> %s" % (k, old["values"].get(k), new["values"].get(k)) for k in keys if old["values"].get(k) != new["values"].get(k)]
        add("compare", name % "values", WARN if lines else PASS, "%d values, %d different" % (len(keys), len(lines)), details=lines)
        lines = []
        for k in sorted(set(old["metrics"]) & set(new["metrics"])):
            a, b = old["metrics"][k], new["metrics"][k]
            if abs(b - a) > max(a * SAME_PERCENT / 100.0, 0 if k.startswith("ram.") else SAME_TICKS):
                lines.append("%s: %d -> %d (%+.1f %%)" % (k, a, b, 100.0 * (b - a) / max(1, a)))
        add("compare", name % "measures", WARN if lines else PASS, "%d measures, %d different" % (len(new["metrics"]), len(lines)),
            details=lines)
        changed = []
        images = []
        for scene in sorted(set(old["files"]) & set(new["files"])):
            paths = (old["files"][scene], new["files"][scene])
            count, diff = media.compare_images(media.read_png(paths[0]), media.read_png(paths[1]), 0)
            if not count:
                continue
            changed.append("%s: %d pixels" % (scene, count))
            images += [("%s before" % scene, paths[0]), ("%s after" % scene, paths[1])]
            if diff is not None:
                path = self.results.image_path("compare/%s/%s/diff.png" % (variant, scene))
                media.write_png(path, diff)
                images.append(("%s: %d pixels" % (scene, count), path))
        views = sorted(set(old["pictures"]) & set(new["pictures"]))
        others = [v for v in views if old["pictures"][v] != new["pictures"][v]]
        if others:
            changed.append("%d anti-glitch views: %s" % (len(others), ", ".join(others)))
        lost = sorted((set(old["files"]) | set(old["pictures"])) - set(new["files"]) - set(new["pictures"]))
        add("compare", name % "pictures", FAIL if lost else WARN if changed else PASS, "%d scenes and %d views, %d different"
            % (len(new["files"]), len(new["pictures"]), len(changed) - bool(others) + len(others)),
            details=["not shown any more: %s" % ", ".join(lost)] * bool(lost) + changed, images=images)

    def check_audio(self, name, slug, wav, last_frame, max_shift=0):
        layer = "4 audio"
        try:
            rate, _, samples = media.read_wav(wav)
        except (OSError, ValueError) as e:
            self.results.add(layer, name, FAIL, "no sound recorded: %s" % e)
            return
        end = int(rate * last_frame / FPS)
        if len(samples) < end:
            self.results.add(layer, name, FAIL, "sound too short: %.1f s, %.1f s expected" % (len(samples) / rate, end / rate))
            return
        envelope = media.audio_envelope(samples, rate, 0, end)
        golden_path = os.path.join(GOLDEN, "samples", slug, "audio.json")
        golden = load_json(golden_path, None)
        loud = sum(1 for v in envelope if v > -50)
        if self.args.approve:
            if golden is None or golden.get("envelope") != envelope:
                save_json(golden_path, {"rate": rate, "block_ms": 100, "envelope": envelope})
                self.approve(os.path.relpath(golden_path, TESTS_DIR).replace("\\", "/"))
            return
        if golden is None:
            self.results.add(layer, name, NEW, "no reference (%d blocks with sound of %d)" % (loud, len(envelope)))
            return
        tolerance = self.tol.get("audio_db", 3.0)
        bad, compared = media.compare_envelopes(golden["envelope"], envelope, tolerance)
        allowed = max(1, int(compared * self.tol.get("audio_max_blocks_percent", 5.0) / 100.0))
        if bad > allowed and max_shift:
            # The same sound sooner or later (the timing changed): the envelope shifted by whole blocks of 100 ms
            ref = golden["envelope"]
            blocks = int(max_shift / FPS * 10) + 1
            for d in range(1, blocks + 1):
                for sign in (1, -1):
                    k = sign * d
                    a, b = (ref[:len(ref) - d], envelope[d:]) if k > 0 else (ref[d:], envelope[:len(envelope) - d])
                    shifted_bad, shifted_compared = media.compare_envelopes(a, b, tolerance)
                    if shifted_bad <= max(1, int(shifted_compared * self.tol.get("audio_max_blocks_percent", 5.0) / 100.0)):
                        self.results.add(layer, name, WARN, "the same sound %d ms %s: the timing changed (--approve if intended)"
                                         % (100 * d, "later" if k > 0 else "sooner"))
                        return
        self.results.add(layer, name, FAIL if bad > allowed else PASS,
                         "%d blocks of 100 ms different of %d with sound" % (bad, compared), quiet=bad == 0,
                         details=self.reason(os.path.relpath(golden_path, TESTS_DIR).replace("\\", "/")) if bad else None)


_process = {}


def start_process(args, exe, firmware, display, counter):
    """A process of a parallel run: its own Mednafen, the same directories."""
    with counter.get_lock():
        counter.value += 1
        slot = counter.value
    _process["run"] = run = Run(args, clean=False)
    _process["med"] = emulator.Mednafen(exe, firmware, run.work, display, slot)


def run_in_process(task):
    """A task: (method of Run, job). Returns its output, its results and the references it changed."""
    method, job = task
    run = _process["run"]
    run.results.items = []
    run.approved = 0
    known = dict(run.reasons)
    out = io.StringIO()
    value = None
    with contextlib.redirect_stdout(out):
        try:
            value = getattr(run, method)(_process["med"], job)
        except Exception:  # noqa: BLE001 (a test must not stop the others)
            run.results.add("harness", job.key, FAIL, "error of the harness", details=traceback.format_exc().splitlines()[-12:])
    key = "rom:%s" % job.variant
    return {"text": out.getvalue(), "items": run.results.items, "approved": run.approved, "value": value,
            "reasons": {k: v for k, v in run.reasons.items() if known.get(k) != v},
            "values": {job.variant: run.values[job.variant]} if job.rom and job.variant in run.values else {},
            "budgets": {key: run.budgets[key]} if job.rom and key in run.budgets else {}}


def run_tasks(run, tasks, exe, firmware, display):
    """The tasks in parallel, their output in order. Returns their values."""
    values = []
    if not tasks:
        return values
    counter = multiprocessing.Value("i", 0)
    count = max(1, min(run.args.jobs, len(tasks)))
    with multiprocessing.Pool(count, start_process, (run.args, exe, firmware, display, counter)) as pool:
        for done in pool.imap(run_in_process, tasks):
            sys.stdout.write(done["text"])
            sys.stdout.flush()
            run.results.items += done["items"]
            run.approved += done["approved"]
            run.values.update(done["values"])
            run.reasons.update(done["reasons"])
            run.budgets.update(done["budgets"])
            values.append(done["value"])
        pool.close()
        pool.join()
    return values


@contextlib.contextmanager
def emulators(run):
    """(Mednafen, the BIOS, the display), None if they are not found."""
    exe = emulator.find_mednafen(REPO, run.args.mednafen)
    firmware = emulator.find_firmware(REPO, exe) if exe else None
    if exe is None or firmware is None:
        run.results.add("1-2 rom", "mednafen", FAIL, "Mednafen not found (Emulators/mednafen/mednafen.exe, option --mednafen)"
                        if exe is None else "Saturn BIOS not found (Emulators/mednafen/firmware)")
        yield None
        return
    with emulator.Xvfb() as x:
        yield exe, firmware, x.display


def finish(run, title, summary):
    path = run.results.write(title, summary)
    print("\n" + "\n".join(summary))
    print("Report: %s" % path)
    return 1 if run.results.count(FAIL) else 0


def main_compare(run):
    start = time.time()
    before = run.args.compare
    print("Jo Engine: %s compared with the working tree" % before)
    try:
        pairs = run.compare_jobs(run.compare_engine(before))
    except (OSError, ValueError) as e:
        print("  %s" % e)
        return 2
    if not pairs:
        print("  no variant of the test ROM: %s" % " ".join(run.args.only))
        return 2
    with emulators(run) as found:
        if found:
            jobs = [j for pair in pairs for j in pair]
            keys = [run.compare_key(j, found[0]) for j in jobs]
            sides = [run.load_side(k) for k in keys]
            todo = [i for i, side in enumerate(sides) if side is None]
            if len(todo) < len(jobs):
                print("  already measured: %s" % ", ".join("%s %s" % (os.path.basename(os.path.dirname(j.out_dir)), j.variant)
                                                           for i, j in enumerate(jobs) if i not in todo))
            if todo:
                run.run_builds([jobs[i] for i in todo])
            todo = [i for i in todo if jobs[i].ok]
            for i, result in zip(todo, run_tasks(run, [("collect_rom", jobs[i]) for i in todo], *found)):
                if result:
                    sides[i] = (jobs[i].sizes, result)
                    run.save_side(keys[i], *sides[i])
            print("\nDifferences")
            for i, (_, job) in enumerate(pairs):
                old, new = sides[2 * i], sides[2 * i + 1]
                if old and new:
                    run.compare_sizes(job.variant, old[0], new[0])
                    run.compare_rom(job.variant, old[1], new[1])
    r = run.results
    return finish(run, "Jo Engine: %s compared" % before, ["compare: %d the same, %d different, %d broken, %.0f s" % (
        sum(1 for i in r.items if i["layer"] == "compare" and i["status"] == PASS),
        sum(1 for i in r.items if i["layer"] == "compare" and i["status"] == WARN), r.count(FAIL), time.time() - start)])


def main():
    parser = argparse.ArgumentParser(description="Regression tests of the Jo Engine (Mednafen)")
    parser.add_argument("--full", action="store_true", help="all the layers (long): variants, images, measures, samples")
    parser.add_argument("--approve", action="store_true", help="record the results as the new references (implies --full)")
    parser.add_argument("--why", metavar="TEXT", help="with --approve: the reason of the change, kept with each reference "
                                                       "(tests/golden/reasons.json) and shown when it fails")
    parser.add_argument("--only", nargs="+", metavar="PATTERN", help="only the samples (or 'rom') whose name contains a pattern")
    parser.add_argument("--rom-only", action="store_true", help="the test ROM only, not the samples")
    parser.add_argument("--step", nargs="+", metavar="NAME", help="only the steps of the test ROM whose name contains a name "
                                                                  "(the first variant, the others: --only 'rom release')")
    parser.add_argument("--list-steps", action="store_true", help="the names of the steps of the test ROM")
    parser.add_argument("--compare", nargs="?", const="HEAD", metavar="BEFORE", help="the test ROM with 2 engines: BEFORE (a "
                        "directory or a commit, HEAD without a name), then the one of the working tree; only the differences")
    parser.add_argument("--no-build", action="store_true", help="use the builds of the last run")
    parser.add_argument("--no-audio", action="store_true", help="samples without sound (faster: no real time)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="parallel builds and emulators")
    parser.add_argument("--mednafen", help="mednafen executable (default: Emulators/mednafen/mednafen.exe, $MEDNAFEN)")
    parser.add_argument("--compiler-dir", help="Compiler directory (default: Compiler)")
    parser.add_argument("--work", help="work directory (default: tests/_work)")
    args = parser.parse_args()

    if args.list_steps:
        print("\n".join(list_steps()))
        return 0
    if args.approve and (args.step or args.compare):
        parser.error("--approve records whole runs: not with --step or --compare")
    if args.approve and not (args.why or "").strip():
        parser.error('--approve needs the reason of the change: --approve --why "..."')
    args.origin = origin() if args.approve else None
    unknown = [s for s in args.step or [] if not any(s in name for name in list_steps())]
    if unknown:
        parser.error("no step of the test ROM contains: %s (see --list-steps)" % ", ".join(unknown))

    run = Run(args)
    if args.compare:
        return main_compare(run)
    mode = "approve" if args.approve else "steps" if args.step else "full" if run.full else "quick"
    print("Jo Engine regression tests (%s)" % mode)
    start = time.time()
    jobs = run.build_jobs()
    if args.no_build:
        for job in jobs:
            cue = os.path.join(job.out_dir, "src", "game.cue")
            job.ok = os.path.exists(cue)
            job.cue = cue if job.ok else None
            job.sizes = build.parse_map(os.path.join(job.out_dir, "src", "game.map"))
            if not job.ok:
                run.results.add("0 build", job.key, FAIL, "no build (run without --no-build)")
    else:
        run.run_builds(jobs)
    if not args.step:
        run.check_sizes(jobs)

    rom_jobs = [j for j in jobs if j.name == "test rom" and j.ok and j.variant not in run.config["rom"].get("build_only", [])]
    sample_jobs = [j for j in jobs if j.name != "test rom" and j.ok and j.variant == "default"
                   and j.name not in run.config.get("samples", {}).get("boot", {}).get("skip", [])]
    check_jobs = [j for j in jobs if j.name != "test rom" and j.ok and j.variant.startswith("check ")]
    if rom_jobs or (run.full and sample_jobs) or check_jobs:
        with emulators(run) as found:
            if found:
                run_tasks(run, [("run_rom", j) for j in rom_jobs], *found)
                if run.full and sample_jobs:
                    print("\n[6] Samples in Mednafen (%d%s)" % (len(sample_jobs), ", with sound: real time" if not args.no_audio else ""))
                    # (with the sound, at the real speed: one at a time, a slow computer would make holes in it)
                    if args.no_audio:
                        run_tasks(run, [("run_sample", j) for j in sample_jobs], *found)
                    else:
                        med = emulator.Mednafen(found[0], found[1], run.work, found[2])
                        for job in sample_jobs:
                            run.run_sample(med, job)
                if check_jobs:
                    print("\n[7] Checks of the samples (%d)" % len(check_jobs))
                    run_tasks(run, [("run_check", j) for j in check_jobs], *found)

    if args.approve:
        save_json(run.values_path, run.values)
        save_json(run.budgets_path, run.budgets)
        save_json(run.reasons_path, run.reasons)
    r = run.results
    summary = ["%s: %d passed, %d failed, %d warnings, %d new, %.0f s" % (mode, r.count(PASS), r.count(FAIL), r.count(WARN),
                                                                         r.count(NEW), time.time() - start)]
    if args.approve:
        summary.append("%d references updated in tests/golden (to commit)" % run.approved)
    elif r.count(NEW):
        summary.append("New results without reference: check them in the report, then run_tests --approve")
    return finish(run, "Jo Engine tests (%s)" % mode, summary)


if __name__ == "__main__":
    sys.exit(main())
