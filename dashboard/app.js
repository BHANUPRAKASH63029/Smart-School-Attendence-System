(function () {
  "use strict";

  const el = (id) => document.getElementById(id);

  const connBadge = el("conn-badge");
  const refreshBtn = el("refresh-btn");
  const apiKeyInput = el("api-key-input");
  const statusMsg = el("status-msg");
  const kpiTotalEvents = el("kpi-total-events");
  const kpiStudents = el("kpi-students");
  const kpiDevices = el("kpi-devices");
  const kpiLastSync = el("kpi-last-sync");
  const tzLabel = el("tz-label");
  const filterDate = el("filter-date");
  const filterStudent = el("filter-student");
  const clearFiltersBtn = el("clear-filters-btn");
  const attendanceTbody = el("attendance-tbody");
  const studentsTbody = el("students-tbody");
  const checkinStudent = el("checkin-student");
  const checkinType = el("checkin-type");
  const checkinMethod = el("checkin-method");
  const checkinForm = el("checkin-form");
  const studentForm = el("student-form");

  const startCamBtn = el("start-cam-btn");
  const snapCamBtn = el("snap-cam-btn");
  const stopCamBtn = el("stop-cam-btn");
  const camVideo = el("camera-video");
  const camCanvas = el("camera-canvas");
  const snapPreview = el("snapshot-preview");
  const camPlaceholder = el("camera-placeholder");

  let studentsById = {};
  let mediaStream = null;

  function setStatus(text, isError) {
    statusMsg.textContent = text || "";
    statusMsg.className = "status-msg " + (text ? (isError ? "err" : "ok") : "");
  }

  function makeCell(text, className) {
    const td = document.createElement("td");
    td.textContent = text;
    if (className) td.className = className;
    return td;
  }

  function makeBadge(text, className) {
    const span = document.createElement("span");
    span.textContent = text;
    span.className = "badge " + className;
    return span;
  }

  function clearChildren(node) {
    while (node.firstChild) node.removeChild(node.firstChild);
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

  async function checkHealth() {
    try {
      await apiFetch("/health");
      connBadge.textContent = "Backend Online";
      connBadge.className = "badge badge-online";
      return true;
    } catch (_) {
      connBadge.textContent = "Backend Offline";
      connBadge.className = "badge badge-offline";
      return false;
    }
  }

  async function loadSummary() {
    const summary = await apiFetch("/api/v1/sync/summary");
    kpiTotalEvents.textContent = String(summary.total_events);
    kpiDevices.textContent = String(summary.unique_devices);
    kpiLastSync.textContent = summary.last_received_at_utc || "—";
    if (summary.display_tz) {
      tzLabel.textContent = summary.display_tz === "Asia/Kolkata" ? "IST" : summary.display_tz;
    }
  }

  async function loadStudents() {
    const students = await apiFetch("/api/v1/students?include_inactive=true");
    studentsById = {};
    kpiStudents.textContent = String(students.length);

    clearChildren(studentsTbody);
    const prevFilter = filterStudent.value;
    const prevCheckin = checkinStudent.value;
    clearChildren(filterStudent);
    clearChildren(checkinStudent);

    const allOpt = document.createElement("option");
    allOpt.value = "";
    allOpt.textContent = "All students";
    filterStudent.appendChild(allOpt);

    const selOpt = document.createElement("option");
    selOpt.value = "";
    selOpt.textContent = "Select registered student";
    checkinStudent.appendChild(selOpt);

    if (students.length === 0) {
      const tr = document.createElement("tr");
      const td = makeCell("No demo students registered yet.", "empty");
      td.colSpan = 4;
      tr.appendChild(td);
      studentsTbody.appendChild(tr);
      return;
    }

    for (const s of students) {
      studentsById[s.student_id] = s;

      const tr = document.createElement("tr");
      tr.appendChild(makeCell(s.student_id, "mono"));
      tr.appendChild(makeCell(s.display_name));
      tr.appendChild(makeCell(s.class_name));
      const statusTd = document.createElement("td");
      statusTd.appendChild(
        makeBadge(s.active_status ? "Active" : "Inactive", s.active_status ? "badge-online" : "badge-offline")
      );
      tr.appendChild(statusTd);
      studentsTbody.appendChild(tr);

      const fOpt = document.createElement("option");
      fOpt.value = s.student_id;
      fOpt.textContent = s.student_id + " — " + s.display_name;
      filterStudent.appendChild(fOpt);

      if (s.active_status) {
        const cOpt = document.createElement("option");
        cOpt.value = s.student_id;
        cOpt.textContent = s.student_id + " — " + s.display_name + " (" + s.class_name + ")";
        checkinStudent.appendChild(cOpt);
      }
    }

    filterStudent.value = prevFilter;
    checkinStudent.value = prevCheckin;
  }

  async function loadAttendance() {
    const params = new URLSearchParams();
    params.set("limit", "100");
    if (filterDate.value) params.set("date", filterDate.value);
    if (filterStudent.value) params.set("student_id", filterStudent.value);

    const rows = await apiFetch("/api/v1/attendance?" + params.toString());
    clearChildren(attendanceTbody);

    if (rows.length === 0) {
      const tr = document.createElement("tr");
      const td = makeCell("No attendance records match the current filter.", "empty");
      td.colSpan = 6;
      tr.appendChild(td);
      attendanceTbody.appendChild(tr);
      return;
    }

    for (const ev of rows) {
      const tr = document.createElement("tr");
      tr.appendChild(makeCell(ev.event_timestamp_local));

      const stu = studentsById[ev.student_id];
      tr.appendChild(makeCell(stu ? ev.student_id + " — " + stu.display_name : ev.student_id));

      const typeTd = document.createElement("td");
      typeTd.appendChild(makeBadge(ev.event_type, "badge-neutral"));
      tr.appendChild(typeTd);

      const methodTd = document.createElement("td");
      methodTd.appendChild(
        makeBadge(ev.recognition_method, ev.recognition_method === "mock" ? "badge-mock" : "badge-neutral")
      );
      tr.appendChild(methodTd);

      tr.appendChild(makeCell(ev.device_id, "mono"));

      const idTd = makeCell(ev.event_id.slice(0, 8) + "...", "mono");
      idTd.title = ev.event_id;
      tr.appendChild(idTd);

      attendanceTbody.appendChild(tr);
    }
  }

  async function refreshAll() {
    const online = await checkHealth();
    if (!online) return;
    try {
      await loadSummary();
      await loadStudents();
      await loadAttendance();
    } catch (err) {
      setStatus("Failed to load data: " + err.message, true);
    }
  }

  studentForm.addEventListener("submit", async function (evt) {
    evt.preventDefault();
    const apiKey = apiKeyInput.value.trim();
    if (!apiKey) {
      setStatus("Enter your SSA_API_KEY above to register a demo student.", true);
      return;
    }
    const payload = {
      student_id: el("stu-id").value.trim(),
      display_name: el("stu-name").value.trim(),
      class_name: el("stu-class").value.trim(),
      admission_number: el("stu-adm").value.trim(),
      active_status: true,
    };
    try {
      await apiFetch("/api/v1/students", {
        method: "POST",
        headers: { "Content-Type": "application/json", "X-API-Key": apiKey },
        body: JSON.stringify(payload),
      });
      studentForm.reset();
      setStatus("Registered demo student " + payload.student_id + ".", false);
      await refreshAll();
    } catch (err) {
      setStatus("Could not register student: " + err.message, true);
    }
  });

  checkinForm.addEventListener("submit", async function (evt) {
    evt.preventDefault();
    const apiKey = apiKeyInput.value.trim();
    if (!apiKey) {
      setStatus("Enter your SSA_API_KEY above to record a demo event.", true);
      return;
    }
    const studentId = checkinStudent.value;
    if (!studentId) {
      setStatus("Select a registered student first.", true);
      return;
    }
    const utcIso = new Date().toISOString().replace(/\.\d{3}Z$/, "Z");
    const eventId = generateUuidV4();
    const payload = {
      events: [
        {
          event_id: eventId,
          student_id: studentId,
          event_timestamp_utc: utcIso,
          event_type: checkinType.value,
          recognition_method: checkinMethod.value,
          device_id: "dashboard-demo",
        },
      ],
    };
    try {
      const res = await apiFetch("/api/v1/attendance/sync", {
        method: "POST",
        headers: { "Content-Type": "application/json", "X-API-Key": apiKey },
        body: JSON.stringify(payload),
      });
      setStatus(
        "Recorded " + checkinType.value + " for " + studentId + " (" + checkinMethod.value + ", ack=" + res.acknowledged_ids.length + ").",
        false
      );
      await refreshAll();
    } catch (err) {
      setStatus("Could not record event: " + err.message, true);
    }
  });

  async function startCamera() {
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      setStatus("Browser camera API unavailable (try localhost in Chrome/Edge).", true);
      return;
    }
    try {
      mediaStream = await navigator.mediaDevices.getUserMedia({ video: true, audio: false });
      camVideo.srcObject = mediaStream;
      camVideo.hidden = false;
      snapPreview.hidden = true;
      camPlaceholder.hidden = true;
      startCamBtn.disabled = true;
      snapCamBtn.disabled = false;
      stopCamBtn.disabled = false;
      setStatus("Laptop webcam preview active locally in browser (nothing uploaded).", false);
    } catch (err) {
      setStatus("Could not access laptop camera: " + err.message, true);
    }
  }

  function captureSnapshot() {
    if (!mediaStream || !camVideo.videoWidth) return;
    camCanvas.width = camVideo.videoWidth;
    camCanvas.height = camVideo.videoHeight;
    camCanvas.getContext("2d").drawImage(camVideo, 0, 0);
    snapPreview.src = camCanvas.toDataURL("image/jpeg", 0.8);
    snapPreview.hidden = false;
    checkinMethod.value = "mock";
    setStatus("Local snapshot captured (not uploaded). Method switched to mock.", false);
  }

  function stopCamera() {
    if (mediaStream) {
      for (const track of mediaStream.getTracks()) track.stop();
      mediaStream = null;
    }
    camVideo.srcObject = null;
    camVideo.hidden = true;
    snapPreview.hidden = true;
    camPlaceholder.hidden = false;
    startCamBtn.disabled = false;
    snapCamBtn.disabled = true;
    stopCamBtn.disabled = true;
  }

  startCamBtn.addEventListener("click", startCamera);
  snapCamBtn.addEventListener("click", captureSnapshot);
  stopCamBtn.addEventListener("click", stopCamera);

  refreshBtn.addEventListener("click", refreshAll);
  filterDate.addEventListener("change", () => loadAttendance().catch((e) => setStatus(e.message, true)));
  filterStudent.addEventListener("change", () => loadAttendance().catch((e) => setStatus(e.message, true)));
  clearFiltersBtn.addEventListener("click", () => {
    filterDate.value = "";
    filterStudent.value = "";
    loadAttendance().catch((e) => setStatus(e.message, true));
  });

  refreshAll();
  setInterval(checkHealth, 15000);
})();
