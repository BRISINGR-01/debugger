import fs from "fs";
import path from "path";

export type Config = {
	command: string | undefined;
	ioFilePath: string | undefined;
	excludePattern: string[];
	shouldRestart: boolean;
	disable: boolean;
	shouldWatch: boolean;
	httpPort: number;
	includeHeaders: string[];
};

const defaultData: Config = {
	command: undefined,
	ioFilePath: undefined,
	excludePattern: [],
	shouldRestart: true,
	disable: false,
	shouldWatch: true,
	httpPort: 5634,
	includeHeaders: [],
};

function mergeConfigs(primary: Record<string, any>, secondary: Record<string, any>) {
	const res: Record<string, any> = {};

	for (const key in defaultData) {
		if (key in secondary) res[key] = secondary[key];
		if (key in primary) res[key] = primary[key];
	}

	return res as Config;
}

export default function loadConfig(options: Config, debugDir: string) {
	console.info("Loading config");

	const file = path.join(debugDir, ".dbg-config.json");

	fs.mkdirSync(path.dirname(file), { recursive: true });

	let data: Config = mergeConfigs(options, defaultData);

	if (fs.existsSync(file)) {
		console.info("Loading config file");
		const loaded = load(file);
		data = mergeConfigs(options, loaded);
	} else {
		console.info("Creating config file");
	}

	data.ioFilePath = path.join(debugDir, ".dbg-socket");
	save(file, data);
	return data;
}

function load(file: string) {
	try {
		const loaded = JSON.parse(fs.readFileSync(file).toString()) as unknown as Config;
		return loaded && typeof loaded === "object" ? loaded : defaultData;
	} catch {}

	return defaultData;
}

function save(file: string, data: Config) {
	fs.writeFileSync(file, JSON.stringify(data));
}
