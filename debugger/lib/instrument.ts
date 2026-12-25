import { execSync } from "child_process";
import fs from "fs";
import path from "path";
import type { Config } from "./config.ts";
import { buildExcludeMatcher, debugDirName, makeSymlink, needsUpdate } from "./utils.ts";

const jsInstrumenterPath = path.resolve(import.meta.dirname, "../../instrumenters/js/src");

type Instrumenter = {
	prepare(srcRoot: string, debugDir: string): void;
	instrument(srcRoot: string, debugDir: string, files: string[], cfg: Config): void;
};

const JSInstrumenter: Instrumenter = {
	prepare(srcRoot: string, debugDir: string) {
		execSync(`node ${path.join(jsInstrumenterPath, "index.js")} prepare-dest '${srcRoot}' '${debugDir}'`, {
			cwd: srcRoot,
		});
	},
	instrument(srcRoot: string, debugDir: string, files: string[], cfg: Config) {
		execSync(
			`node ${path.join(jsInstrumenterPath, "index.js")} instrument '${srcRoot}' '${debugDir}' '${JSON.stringify(files)}'`,
			{ cwd: srcRoot, stdio: "inherit" },
		);
	},
};

const cppInstrumenterPath = path.resolve(import.meta.dirname, "../../instrumenters/cpp/");

const CPPInstrumenter: Instrumenter = {
	prepare(srcRoot: string, debugDir: string) {
		
	},
	instrument(srcRoot: string, debugDir: string, files: string[], cfg: Config) {
		const cxx = new Set<string>();
		const headers = new Set<string>(cfg.includeHeaders);

		for (const file of files) {
			if (file.endsWith(".hpp")) {
				headers.add(path.dirname(file));
			} else {
				cxx.add(file);
			}
		}

		if (cxx.size === 0) return;
		const isC =  [...cxx.values()].every((file) => file.endsWith(".c"));

		const cmd = `${isC ? "clang" : "clang++"} \
				-std=c++20 -ferror-limit=0 -fsyntax-only \
        -fplugin=${path.resolve(cppInstrumenterPath, "build", "Instrumenter.so")} \
        -fplugin-arg-instrumenter-${debugDir} \
        ${[...headers
					.values()]
					.map((h) => `-I${h}`)
					.join(" ")} \
        ${[...cxx
					.values()]
					.map((f) => `'${f}'`)
					.join(" ")}`;

		console.info("------------------------------------------------------------");
		console.log(cmd);
		console.info("------------------------------------------------------------");

		try {
			execSync(cmd, { cwd: srcRoot });
		} catch (error) {
			console.error(`Command failed: ${cmd}`);
		}
	},
};

export function chooseInstrumenter(file: string) {
	const ext = path.extname(file);
	switch (ext) {
		case ".js":
		case ".jsx":
		case ".mjs":
		case ".cjs":
		case ".ts":
		case ".tsx":
		case ".mts":
		case ".cts":
			return JSInstrumenter;
		case ".c":
		case ".h":
		case ".cpp":
		case ".hpp":
			return CPPInstrumenter;
	}
	return null;
}

export function prepareFileAndGetInstr(
	srcRoot: string,
	file: string,
	debugDir: string,
	isExcluded: (_: string) => boolean,
) {
	const pathInSrc = path.join(srcRoot, file);
	const pathInDbg = path.join(debugDir, file);

	if (!needsUpdate(pathInSrc, pathInDbg)) return null;

	const inst = chooseInstrumenter(file)!;
	if (!inst || isExcluded(file)) {
		makeSymlink(pathInSrc, path.resolve(debugDir, file));
		return null;
	}

	if (fs.existsSync(pathInDbg) && fs.lstatSync(pathInDbg).isSymbolicLink()) {
		fs.unlinkSync(pathInDbg);
	} else {
		fs.mkdirSync(path.dirname(pathInDbg), { recursive: true });
	}

	return inst;
}

export function setupDebugDir(srcRoot: string, config: Config) {
	console.info("Inspecting files");

	const debugDir = path.resolve(srcRoot, debugDirName);
	fs.mkdirSync(debugDir, { recursive: true });

	const isExcluded = buildExcludeMatcher(srcRoot, config.excludePattern);
	const files = enumerateProjectFiles(srcRoot, srcRoot, debugDir, isExcluded);

	const instMap = new Map<Instrumenter, string[]>();
	for (const file of files) {
		const inst = prepareFileAndGetInstr(srcRoot, file, debugDir, isExcluded);
		if (!inst) continue;

		if (instMap.has(inst)) {
			instMap.get(inst)!.push(file);
		} else {
			instMap.set(inst, [file]);
		}
	}

	console.info("Instrumenting files");

	for (const inst of instMap.keys()) {
		try {
			inst.prepare(srcRoot, debugDir);
			inst.instrument(srcRoot, debugDir, instMap.get(inst)!, config);
		} catch (error) {
			console.error(error);
		}
	}

	return debugDir;
}

function enumerateProjectFiles(
	dir: string,
	rootSrc: string,
	debugDir: string,
	isExcluded: (_: string) => boolean,
	entries = new Set<string>(),
) {
	if (isExcluded(dir)) return entries;

	for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
		if (isExcluded(entry.name))
			continue;

		const pathInSrc = path.resolve(dir, entry.name);
		const relPath = path.relative(rootSrc, pathInSrc);

		if (relPath === debugDirName) continue;

		if (entry.isDirectory()) {
			enumerateProjectFiles(pathInSrc, rootSrc, debugDir, isExcluded, entries);
			continue;
		}

		entries.add(relPath);
	}

	return entries;
}
