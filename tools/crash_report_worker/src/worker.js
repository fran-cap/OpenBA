// tools/crash_report_worker/src/worker.js -- the receiving end of OpenBA's crash / hang reports.
//
// POST /v1/report, body = the scrubbed report text the game shows the player before it is sent
// (src/diag/crash_report.h). The Worker files it in a private GitHub repository: one issue per
// fingerprint (kind + version + platform + the top frames), a short comment on that issue for every
// later report of the same crash. It keeps nothing itself: no database, no log line with the
// sender's address. README.md alongside has the deploy steps and the limits.

const MAX_BODY_BYTES = 256 * 1024;
const MAX_ISSUE_CHARS = 60000;        // GitHub refuses an issue body over 65536 characters
const MAX_COMMENTS_PER_ISSUE = 100;   // one crash cannot flood the repository
const FINGERPRINT_FRAMES = 6;
const USER_AGENT_PREFIX = "OpenBA/";

export default {
    async fetch(request, env) {
        const url = new URL(request.url);
        if (url.pathname !== "/v1/report") {
            return text(404, "not found");
        }
        if (request.method !== "POST") {
            return text(405, "POST only");
        }
        const agent = request.headers.get("User-Agent") || "";
        if (!agent.startsWith(USER_AGENT_PREFIX)) {
            return text(403, "refused");
        }
        const declared = Number(request.headers.get("Content-Length") || "0");
        if (declared > MAX_BODY_BYTES) {
            return text(413, "too large");
        }

        // The sender's address is the rate limiter's key and nothing else: it is not stored or logged.
        if (env.LIMITER) {
            const address = request.headers.get("CF-Connecting-IP") || "unknown";
            const { success } = await env.LIMITER.limit({ key: address });
            if (!success) {
                return text(429, "slow down");
            }
        }

        const bytes = await request.arrayBuffer();
        if (bytes.byteLength === 0 || bytes.byteLength > MAX_BODY_BYTES) {
            return text(413, "empty or too large");
        }
        const report = new TextDecoder("utf-8", { fatal: false }).decode(bytes);
        const header = parseHeader(report);
        if (header === null) {
            return text(400, "not a report");
        }

        const fingerprint = await fingerprintOf(header, report);
        const label = "fp:" + fingerprint;
        try {
            const existing = await findIssue(env, label);
            if (existing === null) {
                const number = await createIssue(env, header, report, label);
                return text(201, "filed " + number);
            }
            if (existing.comments < MAX_COMMENTS_PER_ISSUE) {
                await addComment(env, existing.number, header);
            }
            return text(200, "counted " + existing.number);
        } catch (error) {
            // The message names the GitHub call and its status, never the token.
            console.log("github: " + error.message);
            return text(502, "could not file");
        }
    },
};

function text(status, message) {
    return new Response(message + "\n", {
        status,
        headers: { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store" },
    });
}

// The report opens with "Key: value" lines up to the first blank line. The first must be
// "OpenBA-Report: 1"; Kind, Version and Platform are required.
export function parseHeader(report) {
    const lines = report.split(/\r?\n/);
    if (lines.length === 0 || lines[0].trim() !== "OpenBA-Report: 1") {
        return null;
    }
    const header = {};
    for (let i = 1; i < lines.length && i < 40; i++) {
        const line = lines[i];
        if (line.trim() === "") {
            break;
        }
        const colon = line.indexOf(":");
        if (colon <= 0) {
            continue;
        }
        header[line.slice(0, colon).trim().toLowerCase()] = clean(line.slice(colon + 1).trim(), 120);
    }
    if (header.kind !== "crash" && header.kind !== "hang") {
        return null;
    }
    if (!/^[0-9]+\.[0-9]+\.[0-9]+[0-9A-Za-z.\-]*$/.test(header.version || "")) {
        return null;
    }
    if (!/^[a-z0-9\-]{2,24}$/.test(header.platform || "")) {
        return null;
    }
    return header;
}

// A header value is shown in an issue title, a label or a comment: one line, no markup.
function clean(value, max) {
    return value.replace(/[^\x20-\x7E]/g, "?").replace(/[`<>\[\]@#]/g, "").slice(0, max);
}

// "<module> + 0x<offset>" frames in the order the log prints them. The offsets are only stable
// within one build, so the version and platform are part of the fingerprint.
export function framesOf(report) {
    const frames = [];
    const pattern = /([A-Za-z0-9_.\-]+)\s*\+\s*0x([0-9A-Fa-f]+)/g;
    let match;
    while ((match = pattern.exec(report)) !== null && frames.length < 64) {
        frames.push(match[1].toLowerCase() + "+" + match[2].toLowerCase().replace(/^0+(?=.)/, ""));
    }
    return frames;
}

export async function fingerprintOf(header, report) {
    const frames = framesOf(report).slice(0, FINGERPRINT_FRAMES);
    const material = [header.kind, header.version, header.commit || "", header.platform, ...frames].join("\n");
    const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(material));
    const hex = [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, "0")).join("");
    return hex.slice(0, 16);
}

async function github(env, method, path, payload) {
    const response = await fetch("https://api.github.com/repos/" + env.GITHUB_REPO + path, {
        method,
        headers: {
            "Authorization": "Bearer " + env.GITHUB_TOKEN,
            "Accept": "application/vnd.github+json",
            "X-GitHub-Api-Version": "2022-11-28",
            "User-Agent": "openba-crash-report-worker",
            "Content-Type": "application/json",
        },
        body: payload === undefined ? undefined : JSON.stringify(payload),
    });
    if (!response.ok) {
        throw new Error(method + " " + path.split("?")[0] + " answered " + response.status);
    }
    return response.json();
}

async function findIssue(env, label) {
    const found = await github(
        env, "GET", "/issues?state=all&per_page=1&labels=" + encodeURIComponent(label));
    if (!Array.isArray(found) || found.length === 0) {
        return null;
    }
    return { number: found[0].number, comments: found[0].comments };
}

function titleOf(header, report) {
    const frames = framesOf(report);
    const where = frames.length > 0 ? frames[0] : "no frame";
    return "[" + header.kind + "] v" + header.version + " " + header.platform + ": " + where;
}

// A long report keeps its head (the header, registers, the stack) and its tail.
export function fitted(report, max) {
    if (report.length <= max) {
        return report;
    }
    const head = Math.floor(max * 0.75);
    const tail = max - head - 64;
    return report.slice(0, head) + "\n\n[... " + (report.length - head - tail) + " characters cut ...]\n\n"
        + report.slice(report.length - tail);
}

async function createIssue(env, header, report, label) {
    // A fence longer than any run of backticks in the report, so the report cannot close it.
    const longest = (report.match(/`+/g) || []).reduce((n, run) => Math.max(n, run.length), 0);
    const fence = "`".repeat(Math.max(3, longest + 1));
    const body = fence + "text\n" + fitted(report, MAX_ISSUE_CHARS) + "\n" + fence + "\n";
    const created = await github(env, "POST", "/issues", {
        title: titleOf(header, report),
        body,
        labels: [label, header.kind, "v" + header.version, header.platform],
    });
    return created.number;
}

async function addComment(env, number, header) {
    const day = new Date().toISOString().slice(0, 10);
    const parts = [day, "v" + header.version, header.platform];
    if (header.renderer) {
        parts.push(header.renderer);
    }
    await github(env, "POST", "/issues/" + number + "/comments", { body: "Seen again: " + parts.join(", ") });
}
