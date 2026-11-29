import { readFileSync, writeFileSync } from "fs";
import { homedir } from "os";
import { join } from "path";
import { pathToFileURL } from "url";

const cePorter = process.env.CE_PORTER ?? join(homedir(), "Development/misc/ce-porter");
const executable = process.argv[2] ?? "build/be300/Dots.exe";
const output = process.argv[3] ?? "build/Dots.BE-300.cbea";

const { buildCbea, cbeaWarnings } = await import(pathToFileURL(join(cePorter, "src/device/cbeabuild.js")).href);

const program = { kind: "file", path: "\\Program Files\\Dots\\Dots.exe", source: "Dots.exe" };
const licence = { kind: "file", path: "\\Program Files\\Dots\\LICENSE-MonaSans.txt", source: "LICENSE-MonaSans.txt" };
const plan = { title: "Dots", operations: [program, licence, { kind: "shortcut", target: program.path }] };
const contents = {
    "Dots.exe": new Uint8Array(readFileSync(executable)),
    "LICENSE-MonaSans.txt": new Uint8Array(readFileSync("assets/LICENSE-MonaSans")),
};
const dataFor = (source) => contents[source];
const ported = { files: new Map([program, licence].map((file) => [file, dataFor(file.source)])) };
for (const warning of cbeaWarnings(plan, dataFor)) console.log(`warning: ${warning}`);
const built = buildCbea(plan, ported);
writeFileSync(output, built);
console.log(`${output}: ${built.length} bytes`);
