"use strict";
// Kept markers menu (Workshop Plus). WorkshopPlusSF.dll answers two requests:
//   "markers"          -> { version, area, markers: [{ id, place, kind, beacon, placed, inside,
//                           distance (meters, or null when not where you are), refusal, inUse, leaving }] }
//   "delete" { id }    -> { ok, later (removed when workshop mode ends), message }
// The list comes nearest first. "close" is OSF UI's own endpoint and closes this view.

const PAGE_VERSION = "0.25.1";

const $ = (id) => document.getElementById(id);
const list = $("markers");
const filter = $("filter");
const deleteButton = $("delete");
const confirmBox = $("confirm");

let markers = [];
let visible = [];       // the rows on screen, in keyboard order
let selected = -1;      // index into visible
let confirming = null;  // the row a Delete waits to be confirmed for
let busy = false;       // a delete waiting for its answer

function distanceText(meters) {
  if (meters === null || meters === undefined || !Number.isFinite(meters)) return "";
  return meters >= 1000 ? (meters / 1000).toFixed(1) + " km" : Math.round(meters) + " m";
}

function capital(text) {
  return text ? text.charAt(0).toUpperCase() + text.slice(1) : text;
}

function placeOf(row) {
  return row.place || "Unnamed place";
}

function noteText(row) {
  const parts = [capital(row.kind || "marker")];
  if (row.placed) parts.push("placed " + row.placed);
  parts.push(row.inside ? "inside" : "outside");
  if (row.distance === null || row.distance === undefined) parts.push("not where you are");
  if (row.refusal) parts.push("the game refuses outposts here (" + row.refusal + ")");
  if (row.leaving) parts.push("removed when you leave workshop mode");
  else if (row.inUse) parts.push("workshop mode is on it");
  return parts.join(" · ");
}

function item(row) {
  const li = document.createElement("li");
  li.setAttribute("role", "option");
  li.setAttribute("aria-selected", "false");
  if (row.beacon) li.classList.add("beacon");
  if (row.leaving) li.classList.add("leaving");
  const name = document.createElement("span");
  name.className = "name";
  name.textContent = placeOf(row);
  const dist = document.createElement("span");
  dist.className = "dist";
  dist.textContent = distanceText(row.distance);
  const note = document.createElement("span");
  note.className = "note";
  note.textContent = noteText(row);
  li.append(name, dist, note);
  li.addEventListener("click", () => {
    if (!confirming) select(visible.indexOf(row));
  });
  row.element = li;
  return li;
}

function empty(text) {
  const li = document.createElement("li");
  li.className = "empty";
  li.textContent = text;
  return li;
}

function render() {
  const keep = selected >= 0 ? visible[selected] : null;
  const words = filter.value.trim().toLowerCase().split(/\s+/).filter(Boolean);
  const matches = (row) => {
    const text = (placeOf(row) + " " + noteText(row)).toLowerCase();
    return words.every((word) => text.includes(word));
  };
  const shown = words.length ? markers.filter(matches) : markers;

  list.replaceChildren(...(shown.length ? shown.map(item) : [empty(markers.length
    ? "Nothing matches the filter."
    : "No kept markers in this game. A marker you keep when you leave workshop mode shows here.")]));
  $("count").textContent = markers.length
    ? "(" + (shown.length === markers.length ? markers.length : shown.length + " of " + markers.length) + ")"
    : "";

  visible = shown;
  let next = keep ? visible.findIndex((r) => r.id === keep.id) : -1;
  if (next < 0 && visible.length) next = 0;
  select(next);
}

function select(index) {
  if (selected >= 0 && visible[selected] && visible[selected].element) {
    visible[selected].element.setAttribute("aria-selected", "false");
  }
  selected = index >= 0 && index < visible.length ? index : -1;
  const row = selected >= 0 ? visible[selected] : null;
  if (row && row.element) {
    row.element.setAttribute("aria-selected", "true");
    row.element.scrollIntoView({ block: "nearest" });
  }
  deleteButton.disabled = !row || row.leaving || busy || confirming !== null;
}

function move(step) {
  if (!visible.length) return;
  select(selected < 0 ? 0 : (selected + step + visible.length) % visible.length);
}

function status(text, kind) {
  const el = $("status");
  el.textContent = text;
  el.className = kind || "";
}

function failure(err) {
  switch (err && err.code) {
    case "unknown-endpoint":
      return "Workshop Plus isn't connected to OSF UI. See WorkshopPlusSF.log (Documents\\My Games\\Starfield\\SFSE\\Logs).";
    case "no-bridge":
      return "Preview mode: no game connection.";
    case "timeout":
      return "No answer from Workshop Plus. See WorkshopPlusSF.log.";
    default:
      return "Failed: " + ((err && (err.message || err.code)) || "unknown error");
  }
}

// ---- Deleting, with a confirmation ---------------------------------------------------------

function askDelete() {
  const row = selected >= 0 ? visible[selected] : null;
  if (!row || row.leaving || busy || confirming) return;
  confirming = row;
  $("confirmText").textContent = "Delete the " + (row.kind || "marker") + " in " + placeOf(row) + "? " +
    (row.inUse ? "Workshop mode is on it, so it goes when you leave workshop mode. " : "") +
    "What was built there stays.";
  confirmBox.hidden = false;
  select(selected);
  $("confirmYes").focus();
}

function cancelDelete() {
  if (!confirming) return;
  confirming = null;
  confirmBox.hidden = true;
  select(selected);
}

async function confirmDelete() {
  const row = confirming;
  if (!row || busy) return;
  confirming = null;
  confirmBox.hidden = true;
  busy = true;
  select(selected);
  status("Deleting…");
  let answer;
  try {
    answer = await osfui.request("delete", { id: row.id });
  } catch (err) {
    busy = false;
    status(failure(err), "error");
    select(selected);
    return;
  }
  busy = false;
  const ok = answer && answer.ok;
  status((answer && answer.message) || (ok ? "Deleted." : "Not deleted."), ok ? "" : "error");
  await scan(true);
}

// ---- Listing -------------------------------------------------------------------------------

let scanning = false;
let scannedAt = 0;

async function scan(keepStatus) {
  if (scanning) return;
  scanning = true;
  if (!keepStatus) status("Looking for kept markers…");
  let reply;
  try {
    reply = await osfui.request("markers", undefined, { timeoutMs: 10000 });
  } catch (err) {
    scanning = false;
    status(failure(err), "error");
    return;
  }
  scanning = false;
  scannedAt = Date.now();
  markers = reply && Array.isArray(reply.markers) ? reply.markers : [];
  $("area").textContent = reply && reply.area ? "You are in " + reply.area : "Workshop Plus";
  render();
  // Patch releases don't change what the page and the DLL exchange: only major.minor must match.
  const series = (version) => String(version).split(".").slice(0, 2).join(".");
  if (reply && reply.version && series(reply.version) !== series(PAGE_VERSION)) {
    status("This menu page is build " + PAGE_VERSION + " but WorkshopPlusSF.dll is " + reply.version +
      ". Install matching files; if this stays, delete OSF UI's views cache.", "error");
  } else if (!keepStatus) {
    status("");
  }
}

$("close").addEventListener("click", () => osfui.send("close"));
$("refresh").addEventListener("click", () => scan());
deleteButton.addEventListener("click", askDelete);
$("confirmYes").addEventListener("click", confirmDelete);
$("confirmNo").addEventListener("click", cancelDelete);
filter.addEventListener("input", render);

document.addEventListener("keydown", (event) => {
  if (confirming) {
    if (event.key === "Escape") {
      event.preventDefault();
      cancelDelete();
    } else if (event.key === "Enter") {
      event.preventDefault();
      if (document.activeElement === $("confirmNo")) cancelDelete();
      else confirmDelete();
    } else if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
      event.preventDefault();
      (document.activeElement === $("confirmYes") ? $("confirmNo") : $("confirmYes")).focus();
    }
    return;
  }
  const typing = document.activeElement === filter;
  switch (event.key) {
    case "Escape":
      event.preventDefault();
      if (filter.value) { filter.value = ""; render(); } else osfui.send("close");
      break;
    case "ArrowDown":
      event.preventDefault();
      move(1);
      break;
    case "ArrowUp":
      event.preventDefault();
      move(-1);
      break;
    case "Delete":
      if (!typing) {
        event.preventDefault();
        askDelete();
      }
      break;
    default:
      if (event.key.length === 1 && !typing && !event.ctrlKey && !event.altKey &&
          !(document.activeElement instanceof HTMLButtonElement && event.key === " ")) {
        filter.focus();
      }
  }
});

// The page stays loaded between openings, so each opening lists again. WorkshopPlusSF.dll emits
// "opened" when OSF UI shows the view; visibility and focus are fallbacks (at most one extra
// listing every few seconds).
function reopen() {
  if (Date.now() - scannedAt > 3000) scan();
}
osfui.on("opened", () => {
  cancelDelete();
  scan();
});
document.addEventListener("visibilitychange", () => {
  if (document.visibilityState === "visible") reopen();
});
window.addEventListener("focus", reopen);

$("build").textContent = "v" + PAGE_VERSION;
scan();
