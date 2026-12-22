(function () {
  "use strict";

  const el = (id) => document.getElementById(id);

  const VIEW_META = {
    overview: ["Overview", "Real-time attendance snapshot and sync health"],
    terminal: ["Live Terminal", "Local laptop camera preview and fallback check-in console"],
    attendance: ["Attendance Log", "Filter, inspect, and export school attendance records"],
    students: ["Students", "Manage synthetic demo student records"],
    sync: ["System & Sync", "API key access, connected terminals, and durability guarantees"],
  };

  let state = {
    apiKey: "",
    students: [],
    studentsById: {},
    attendance: [],
    devices: [],
    summary: null,
    editingStudentId: null,
    mediaStream: null,
  };

  function clearChildren(node) {
    while (node.firstChild) node.removeChild(node.firstChild);
  }

  function makeEl(tag, text, className) {
    const node = document.createElement(tag);
    if (text !== undefined && text !== null) node.textContent = String(text);
    if (className) node.className = className;
    return node;
  }

  function showToast(msg, kind) {
    const box = el("toast-container");
    const t = makeEl("div", msg, "toast " + (kind || ""));
    box.appendChild(t);
    setTimeout(() => {
      if (t.parentNode) t.parentNode.removeChild(t);
    }, 3600);
  }

  function todayIsoLocal() {
    const now = new Date();
    const y = now.getFullYear();
    const m = String(now.getMonth() + 1).padStart(2, "0");
    const d = String(now.getDate()).padStart(2, "0");
    return `${y}-${m}-${d}`;
  }

  function generateUuidV4() {
    if (window.crypto && typeof window.crypto.randomUUID === "function") {
      return window.crypto.randomUUID();
    }
    return "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx".replace(/[xy]/g, function (c) {
      const r = (Math.random() * 16) | 0;
      const v = c === "x" ? r : (r & 0x3) | 0x8;
      return v.toString(16);
    });
  }

  function updateAuthPill() {
    const pill = el("auth-pill");
    if (state.apiKey) {
      pill.textContent = "Write Unlocked";
      pill.className = "pill pill-unlocked";
    } else {
      pill.textContent = "Read-Only";
      pill.className = "pill pill-locked";
    }
  }

  function switchView(viewName) {
    const meta = VIEW_META[viewName] || VIEW_META.overview;
    el("page-title").textContent = meta[0];
    el("page-subtitle").textContent = meta[1];
    document.querySelectorAll(".nav-item").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.view === viewName);
    });
    document.querySelectorAll(".view").forEach((sec) => {
      sec.classList.toggle("active", sec.id === "view-" + viewName);
    });
  }

  async function apiFetch(url, options) {
    const resp = await fetch(url, options);
    if (!resp.ok) {
      let detail = "HTTP " + resp.status;
      try {
        const data = await resp.json();
        if (data && data.detail) detail = data.detail;
      } catch (_) {}
      throw new Error(detail);
    }
    return resp.json();
  }

  function requireKeyOrPrompt() {
    if (state.apiKey) return state.apiKey;
    switchView("sync");
    el("api-key-input").focus();
    showToast("Enter your SSA_API_KEY in System & Sync to unlock write actions.", "err");
    return null;
  }

  async function checkHealth() {
    const badge = el("conn-badge");
    try {
      await apiFetch("/health");
      badge.textContent = "Backend Online";
      badge.className = "pill pill-online";
      return true;
    } catch (_) {
      badge.textContent = "Backend Offline";
      badge.className = "pill pill-offline";
      return false;
    }
  }

  function populateClassSelects() {
    const classes = Array.from(new Set(state.students.map((s) => s.class_name))).sort();
    for (const selectId of ["filter-class", "student-class-filter"]) {
      const sel = el(selectId);
      const prev = sel.value;
      clearChildren(sel);
      sel.appendChild(new Option("All classes", ""));
      for (const c of classes) sel.appendChild(new Option(c, c));
      sel.value = classes.includes(prev) ? prev : "";
    }
  }

  function populateStudentSelects() {
    const filterSel = el("filter-student");
    const checkinSel = el("checkin-student");
    const prevFilter = filterSel.value;
    const prevCheckin = checkinSel.value;

    clearChildren(filterSel);
    clearChildren(checkinSel);
    filterSel.appendChild(new Option("All students", ""));
    checkinSel.appendChild(new Option("Select active student", ""));

    for (const s of state.students) {
      filterSel.appendChild(new Option(`${s.student_id} — ${s.display_name}`, s.student_id));
      if (s.active_status) {
        checkinSel.appendChild(new Option(`${s.student_id} — ${s.display_name} (${s.class_name})`, s.student_id));
      }
    }
    filterSel.value = prevFilter;
    checkinSel.value = prevCheckin;
  }

  function renderOverview() {
    const activeStudents = state.students.filter((s) => s.active_status);
    const today = todayIsoLocal();
    const todayEvents = state.attendance.filter((e) => e.event_timestamp_local.startsWith(today));
    const presentIds = new Set(todayEvents.filter((e) => e.event_type === "check_in").map((e) => e.student_id));
    const rate = activeStudents.length > 0 ? Math.round((presentIds.size / activeStudents.length) * 100) : 0;

    el("kpi-present-today").textContent = String(presentIds.size);
    el("kpi-rate-sub").textContent = activeStudents.length > 0
      ? `${rate}% of active students`
      : "Register demo students to track rate";
    el("kpi-active-students").textContent = String(activeStudents.length);
    el("kpi-total-students-sub").textContent = `${state.students.length} total registered`;

    if (state.summary) {
      el("kpi-total-events").textContent = String(state.summary.total_events);
      el("kpi-devices").textContent = String(state.summary.unique_devices);
      el("kpi-last-sync-foot").textContent = state.summary.last_received_at_utc
        ? `Last: ${state.summary.last_received_at_utc}`
        : "No sync yet";
      el("tz-label").textContent = state.summary.display_tz === "Asia/Kolkata" ? "IST" : state.summary.display_tz;
    }

    // Class-wise horizontal bar chart
    const chart = el("class-chart");
    clearChildren(chart);
    const classes = Array.from(new Set(activeStudents.map((s) => s.class_name))).sort();
    if (classes.length === 0) {
      chart.appendChild(makeEl("div", "Add demo students in Students to see class attendance bars.", "empty"));
    } else {
      for (const cls of classes) {
        const roster = activeStudents.filter((s) => s.class_name === cls);
        const present = roster.filter((s) => presentIds.has(s.student_id)).length;
        const pct = roster.length > 0 ? Math.round((present / roster.length) * 100) : 0;
        const row = makeEl("div", null, "bar-row");
        row.appendChild(makeEl("div", cls, "bar-label"));
        const track = makeEl("div", null, "bar-track");
        const fill = makeEl("div", null, "bar-fill");
        fill.style.width = `${Math.max(pct, present > 0 ? 8 : 0)}%`;
        track.appendChild(fill);
        row.appendChild(track);
        row.appendChild(makeEl("div", `${present}/${roster.length} (${pct}%)`, "bar-stat"));
        chart.appendChild(row);
      }
    }

    // Recent activity feed
    const feed = el("recent-feed");
    clearChildren(feed);
    const recent = state.attendance.slice(0, 5);
    if (recent.length === 0) {
      feed.appendChild(makeEl("div", "No attendance events recorded yet.", "empty"));
    } else {
      for (const ev of recent) {
        const stu = state.studentsById[ev.student_id];
        const label = ev.display_name || (stu ? stu.display_name : "");
        const item = makeEl("div", null, "feed-item");
        const left = makeEl("div");
        left.appendChild(makeEl("div", label ? `${ev.student_id} — ${label}` : ev.student_id, "feed-name"));
        left.appendChild(makeEl("div", `${ev.event_timestamp_local} • ${ev.device_id}`, "feed-meta"));
        item.appendChild(left);
        const bClass = ev.recognition_method === "mock" ? "badge-mock" : "badge-blue";
        item.appendChild(makeEl("span", `${ev.event_type} · ${ev.recognition_method}`, `badge ${bClass}`));
        feed.appendChild(item);
      }
    }
  }

  function renderAttendanceTable(rows) {
    const tbody = el("attendance-tbody");
    clearChildren(tbody);
    if (rows.length === 0) {
      const tr = makeEl("tr");
      const td = makeEl("td", "No attendance records match the current filters.", "empty");
      td.colSpan = 7;
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }
    for (const ev of rows) {
      const tr = makeEl("tr");
      tr.appendChild(makeEl("td", ev.event_timestamp_local));
      const stu = state.studentsById[ev.student_id];
      const name = ev.display_name || (stu ? stu.display_name : "");
      tr.appendChild(makeEl("td", name ? `${ev.student_id} — ${name}` : ev.student_id));
      tr.appendChild(makeEl("td", ev.class_name || (stu ? stu.class_name : "—")));
      const typeTd = makeEl("td");
      typeTd.appendChild(makeEl("span", ev.event_type, "badge badge-neutral"));
      tr.appendChild(typeTd);
      const methodTd = makeEl("td");
      methodTd.appendChild(makeEl("span", ev.recognition_method, "badge " + (ev.recognition_method === "mock" ? "badge-mock" : "badge-blue")));
      tr.appendChild(methodTd);
      tr.appendChild(makeEl("td", ev.device_id, "mono"));
      const idTd = makeEl("td");
      const copyBtn = makeEl("button", ev.event_id.slice(0, 8) + "...", "copy-btn");
      copyBtn.title = `Click to copy full ID: ${ev.event_id}`;
      copyBtn.addEventListener("click", () => {
        if (navigator.clipboard) navigator.clipboard.writeText(ev.event_id).catch(() => {});
        showToast("Copied event ID " + ev.event_id.slice(0, 8) + "...", "ok");
      });
      idTd.appendChild(copyBtn);
      tr.appendChild(idTd);
      tbody.appendChild(tr);
    }
  }

  function renderStudentsTable() {
    const tbody = el("students-tbody");
    clearChildren(tbody);
    const q = el("student-search").value.trim().toLowerCase();
    const cls = el("student-class-filter").value;

    const filtered = state.students.filter((s) => {
      if (cls && s.class_name !== cls) return false;
      if (q && !(`${s.student_id} ${s.display_name} ${s.admission_number}`.toLowerCase().includes(q))) return false;
      return true;
    });

    if (filtered.length === 0) {
      const tr = makeEl("tr");
      const td = makeEl("td", "No students match your search.", "empty");
      td.colSpan = 6;
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }

    for (const s of filtered) {
      const tr = makeEl("tr");
      tr.appendChild(makeEl("td", s.student_id, "mono"));
      tr.appendChild(makeEl("td", s.display_name));
      tr.appendChild(makeEl("td", s.class_name));
      tr.appendChild(makeEl("td", s.admission_number || "—", "mono"));
      const stTd = makeEl("td");
      stTd.appendChild(makeEl("span", s.active_status ? "Active" : "Inactive", "badge " + (s.active_status ? "badge-ok" : "badge-err")));
      tr.appendChild(stTd);

      const actTd = makeEl("td");
      const group = makeEl("div", null, "action-group");
      const editBtn = makeEl("button", "Edit", "btn btn-small btn-secondary");
      editBtn.type = "button";
      editBtn.addEventListener("click", () => startEditStudent(s));
      const toggleBtn = makeEl("button", s.active_status ? "Deactivate" : "Reactivate", "btn btn-small btn-ghost");
      toggleBtn.type = "button";
      toggleBtn.addEventListener("click", () => toggleStudentActive(s));
      group.appendChild(editBtn);
      group.appendChild(toggleBtn);
      actTd.appendChild(group);
      tr.appendChild(actTd);
      tbody.appendChild(tr);
    }
  }

  function renderDevicesTable() {
    const tbody = el("devices-tbody");
    clearChildren(tbody);
    if (state.devices.length === 0) {
      const tr = makeEl("tr");
      const td = makeEl("td", "No terminals have synced events yet.", "empty");
      td.colSpan = 3;
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }
    for (const d of state.devices) {
      const tr = makeEl("tr");
      tr.appendChild(makeEl("td", d.device_id, "mono"));
      tr.appendChild(makeEl("td", String(d.event_count)));
      tr.appendChild(makeEl("td", d.last_event_local));
      tbody.appendChild(tr);
    }
  }

  function buildFilterParams() {
    const params = new URLSearchParams();
    if (el("filter-date").value) params.set("date", el("filter-date").value);
    if (el("filter-class").value) params.set("class_name", el("filter-class").value);
    if (el("filter-student").value) params.set("student_id", el("filter-student").value);
    if (el("filter-method").value) params.set("method", el("filter-method").value);
    return params;
  }

  async function loadFilteredAttendance() {
    const params = buildFilterParams();
    params.set("limit", "200");
    const rows = await apiFetch("/api/v1/attendance?" + params.toString());
    renderAttendanceTable(rows);
  }

  async function refreshAll() {
    const online = await checkHealth();
    if (!online) return;
    try {
      const [summary, students, attendance, devices] = await Promise.all([
        apiFetch("/api/v1/sync/summary"),
        apiFetch("/api/v1/students?include_inactive=true"),
        apiFetch("/api/v1/attendance?limit=200"),
        apiFetch("/api/v1/sync/devices"),
      ]);
      state.summary = summary;
      state.students = students;
      state.studentsById = {};
      for (const s of students) state.studentsById[s.student_id] = s;
      state.attendance = attendance;
      state.devices = devices;

      populateClassSelects();
      populateStudentSelects();
      renderOverview();
      renderStudentsTable();
      renderDevicesTable();
      await loadFilteredAttendance();
    } catch (err) {
      showToast("Failed to load data: " + err.message, "err");
    }
  }

  function startEditStudent(s) {
    state.editingStudentId = s.student_id;
    el("student-form-title").textContent = `Edit ${s.student_id}`;
    el("stu-id").value = s.student_id;
    el("stu-id").disabled = true;
    el("stu-name").value = s.display_name;
    el("stu-class").value = s.class_name;
    el("stu-adm").value = s.admission_number || "";
    el("student-submit-btn").textContent = "Save Changes";
    el("student-cancel-edit").hidden = false;
  }

  function resetStudentForm() {
    state.editingStudentId = null;
    el("student-form-title").textContent = "Register Demo Student";
    el("student-form").reset();
    el("stu-id").disabled = false;
    el("student-submit-btn").textContent = "Add Student";
    el("student-cancel-edit").hidden = true;
  }

  async function toggleStudentActive(s) {
    const key = requireKeyOrPrompt();
    if (!key) return;
    try {
      await apiFetch(`/api/v1/students/${encodeURIComponent(s.student_id)}`, {
        method: "PATCH",
        headers: { "Content-Type": "application/json", "X-API-Key": key },
        body: JSON.stringify({ active_status: !s.active_status }),
      });
      showToast(`${s.student_id} ${s.active_status ? "deactivated" : "reactivated"}.`, "ok");
      await refreshAll();
    } catch (err) {
      showToast("Update failed: " + err.message, "err");
    }
  }

  async function startCamera() {
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      showToast("Camera API unavailable in this browser context.", "err");
      return;
    }
    try {
      state.mediaStream = await navigator.mediaDevices.getUserMedia({ video: true, audio: false });
      el("camera-video").srcObject = state.mediaStream;
      el("camera-video").hidden = false;
      el("camera-reticle").hidden = false;
      el("snapshot-preview").hidden = true;
      el("camera-placeholder").hidden = true;
      el("cam-state-badge").textContent = "Live Local Preview";
      el("cam-state-badge").className = "badge badge-ok";
      el("start-cam-btn").disabled = true;
      el("snap-cam-btn").disabled = false;
      el("stop-cam-btn").disabled = false;
      showToast("Laptop webcam preview active locally (nothing uploaded).", "ok");
    } catch (err) {
      showToast("Could not open laptop camera: " + err.message, "err");
    }
  }

  function captureSnapshot() {
    const video = el("camera-video");
    const canvas = el("camera-canvas");
    if (!state.mediaStream || !video.videoWidth) return;
    canvas.width = video.videoWidth;
    canvas.height = video.videoHeight;
    canvas.getContext("2d").drawImage(video, 0, 0);
    el("snapshot-preview").src = canvas.toDataURL("image/jpeg", 0.82);
    el("snapshot-preview").hidden = false;
    el("camera-reticle").hidden = true;
    el("checkin-method").value = "mock";
    el("cam-state-badge").textContent = "Snapshot Ready (mock)";
    el("cam-state-badge").className = "badge badge-mock";
    showToast("Local snapshot captured. Method set to mock.", "ok");
  }

  function stopCamera() {
    if (state.mediaStream) {
      for (const track of state.mediaStream.getTracks()) track.stop();
      state.mediaStream = null;
    }
    el("camera-video").srcObject = null;
    el("camera-video").hidden = true;
    el("camera-reticle").hidden = true;
    el("snapshot-preview").hidden = true;
    el("camera-placeholder").hidden = false;
    el("cam-state-badge").textContent = "Camera Off";
    el("cam-state-badge").className = "badge badge-neutral";
    el("start-cam-btn").disabled = false;
    el("snap-cam-btn").disabled = true;
    el("stop-cam-btn").disabled = true;
  }

  // Event bindings
  document.querySelectorAll(".nav-item").forEach((btn) => {
    btn.addEventListener("click", () => switchView(btn.dataset.view));
  });
  document.querySelectorAll("[data-goto]").forEach((btn) => {
    btn.addEventListener("click", () => switchView(btn.dataset.goto));
  });

  el("auth-pill").addEventListener("click", () => {
    switchView("sync");
    el("api-key-input").focus();
  });
  async function unlockWithKey() {
    const val = el("api-key-input").value.trim();
    if (!val) {
      showToast("Paste your SSA_API_KEY value first.", "err");
      return;
    }
    try {
      await apiFetch("/api/v1/auth/check", { headers: { "X-API-Key": val } });
      state.apiKey = val;
      updateAuthPill();
      showToast("API key verified — write actions unlocked (in memory only).", "ok");
    } catch (err) {
      state.apiKey = "";
      updateAuthPill();
      showToast("Key rejected: " + err.message, "err");
    }
  }
  el("save-key-btn").addEventListener("click", unlockWithKey);
  el("api-key-input").addEventListener("keydown", (evt) => {
    if (evt.key === "Enter") {
      evt.preventDefault();
      unlockWithKey();
    }
  });
  el("clear-key-btn").addEventListener("click", () => {
    state.apiKey = "";
    el("api-key-input").value = "";
    updateAuthPill();
    showToast("API key cleared from memory.", "ok");
  });

  el("refresh-btn").addEventListener("click", refreshAll);
  el("student-cancel-edit").addEventListener("click", resetStudentForm);

  el("student-form").addEventListener("submit", async (evt) => {
    evt.preventDefault();
    const key = requireKeyOrPrompt();
    if (!key) return;
    try {
      if (state.editingStudentId) {
        await apiFetch(`/api/v1/students/${encodeURIComponent(state.editingStudentId)}`, {
          method: "PATCH",
          headers: { "Content-Type": "application/json", "X-API-Key": key },
          body: JSON.stringify({
            display_name: el("stu-name").value.trim(),
            class_name: el("stu-class").value.trim(),
            admission_number: el("stu-adm").value.trim(),
          }),
        });
        showToast(`Updated student ${state.editingStudentId}.`, "ok");
      } else {
        const id = el("stu-id").value.trim();
        await apiFetch("/api/v1/students", {
          method: "POST",
          headers: { "Content-Type": "application/json", "X-API-Key": key },
          body: JSON.stringify({
            student_id: id,
            display_name: el("stu-name").value.trim(),
            class_name: el("stu-class").value.trim(),
            admission_number: el("stu-adm").value.trim(),
            active_status: true,
          }),
        });
        showToast(`Registered student ${id}.`, "ok");
      }
      resetStudentForm();
      await refreshAll();
    } catch (err) {
      showToast("Student save failed: " + err.message, "err");
    }
  });

  el("checkin-form").addEventListener("submit", async (evt) => {
    evt.preventDefault();
    const key = requireKeyOrPrompt();
    if (!key) return;
    const studentId = el("checkin-student").value;
    if (!studentId) {
      showToast("Select an active student first.", "err");
      return;
    }
    const utcIso = new Date().toISOString().replace(/\.\d{3}Z$/, "Z");
    const eventId = generateUuidV4();
    const eventType = el("checkin-type").value;
    const method = el("checkin-method").value;
    try {
      await apiFetch("/api/v1/attendance/sync", {
        method: "POST",
        headers: { "Content-Type": "application/json", "X-API-Key": key },
        body: JSON.stringify({
          events: [{
            event_id: eventId,
            student_id: studentId,
            event_timestamp_utc: utcIso,
            event_type: eventType,
            recognition_method: method,
            device_id: "dashboard-demo",
          }],
        }),
      });
      const stu = state.studentsById[studentId];
      el("receipt-body").textContent = `${stu ? stu.display_name + " (" + studentId + ")" : studentId} · ${eventType} · ${method} · ${eventId.slice(0, 8)}...`;
      el("last-checkin-card").hidden = false;
      showToast(`Recorded ${eventType} for ${studentId}.`, "ok");
      await refreshAll();
    } catch (err) {
      showToast("Check-in failed: " + err.message, "err");
    }
  });

  for (const id of ["filter-date", "filter-class", "filter-student", "filter-method"]) {
    el(id).addEventListener("change", () => loadFilteredAttendance().catch((e) => showToast(e.message, "err")));
  }
  el("today-filter-btn").addEventListener("click", () => {
    el("filter-date").value = todayIsoLocal();
    loadFilteredAttendance().catch((e) => showToast(e.message, "err"));
  });
  el("clear-filters-btn").addEventListener("click", () => {
    el("filter-date").value = "";
    el("filter-class").value = "";
    el("filter-student").value = "";
    el("filter-method").value = "";
    loadFilteredAttendance().catch((e) => showToast(e.message, "err"));
  });
  el("export-csv-btn").addEventListener("click", () => {
    const params = buildFilterParams();
    window.location.href = "/api/v1/attendance/export.csv?" + params.toString();
    showToast("Downloading attendance CSV...", "ok");
  });

  el("student-search").addEventListener("input", renderStudentsTable);
  el("student-class-filter").addEventListener("change", renderStudentsTable);
  el("start-cam-btn").addEventListener("click", startCamera);
  el("snap-cam-btn").addEventListener("click", captureSnapshot);
  el("stop-cam-btn").addEventListener("click", stopCamera);

  updateAuthPill();
  refreshAll();
  setInterval(checkHealth, 15000);
})();
