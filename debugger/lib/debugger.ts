import { FSWatcher } from "chokidar";
import fs from "fs";
import { ChildProcess } from "node:child_process";
import { EventEmitter } from "node:events";
import path from "node:path";
import type { LogEvent } from "../../json-spec.ts";
import EventsContainer from "./communication/eventsContainer.ts";
import File from "./communication/file.ts";
import type Sink from "./communication/sink.ts";
import StubSink from "./communication/stub.ts";
import loadConfig, { type Config } from "./config.ts";
import { setupDebugDir } from "./instrument.ts";
import { killChild, run } from "./runner.ts";
import { debugDirName, isDev } from "./utils.ts";
import { watchChanges } from "./watcher.ts";

export default class Debugger extends EventEmitter {
	child?: ChildProcess;
	watcher?: FSWatcher;
	restartTimer: NodeJS.Timeout | undefined;
	srcRoot: string;
	debugDir: string = "";
	data: EventsContainer;

	sink: Sink;
	config: Config;

	constructor(options: Config & { srcRoot: string }, data: EventsContainer) {
		super();
		console.info("Starting debug-tracer");

		this.data = data;
		this.srcRoot = path.resolve(options.srcRoot ?? process.cwd());
		this.debugDir = options.disable ? this.srcRoot : path.resolve(this.srcRoot, debugDirName);

		this.config = options.disable ? options : loadConfig(options, this.debugDir);
		this.sink = options.disable ? new StubSink() : new File(this.data, this.config);
	}

	async start() {
		if (!this.config.disable) setupDebugDir(this.srcRoot, this.config);

		await this.sink.start();
		await this.sink.clear();
		this.sink.on("data", (data: LogEvent) => {
			this.data.add(data);

			if (isDev()) {
				fs.writeFileSync("/home/alex/Desktop/VSC/debugger/debugger/lib/dev-log.json", JSON.stringify(this.data));
			}
			this.emit("data", data);
		});
		this.sink.on("clear", () => {
			this.emit("clear");
			this.data.clear();
		});
		this.sink.on("ready", () => this.emit("ready"));

		this.spawn();
		if (this.config.shouldWatch) {
			this.watcher = watchChanges(this.srcRoot, this.debugDir, this.config, () => this.scheduleRestart());
		}

		return this;
	}

	async stop() {
		clearTimeout(this.restartTimer);
		killChild(this.child);
		if (this.watcher) await this.watcher.close();
		await this.sink.stop();
	}

	private spawn() {
		if (!this.config.command) return;

		this.child = run(this.config.command, this.debugDir);
		this.child.on("exit", (code: number) => {
			this.emit("exit", code);

			if (!this.config.shouldWatch) {
				process.exit(0);
			}
		});
	}

	private scheduleRestart() {
		this.sink.clear();
		clearTimeout(this.restartTimer);
		this.restartTimer = setTimeout(() => {
			killChild(this.child);
			this.spawn();
		}, 100);
	}
}
