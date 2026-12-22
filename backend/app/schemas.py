from typing import List, Literal, Optional
from pydantic import BaseModel, Field


class StudentCreate(BaseModel):
    student_id: str = Field(..., min_length=1, max_length=127)
    display_name: str = Field(..., min_length=1, max_length=127)
    class_name: str = Field(..., min_length=1, max_length=127)
    admission_number: Optional[str] = Field(default="", max_length=127)
    active_status: bool = True


class StudentUpdate(BaseModel):
    display_name: Optional[str] = Field(default=None, min_length=1, max_length=127)
    class_name: Optional[str] = Field(default=None, min_length=1, max_length=127)
    admission_number: Optional[str] = Field(default=None, max_length=127)
    active_status: Optional[bool] = None


class StudentOut(BaseModel):
    student_id: str
    admission_number: str
    display_name: str
    class_name: str
    active_status: bool
    updated_at: str


class AttendanceEventIn(BaseModel):
    event_id: str = Field(..., min_length=8, max_length=64)
    student_id: str = Field(..., min_length=1, max_length=127)
    event_timestamp_utc: str = Field(..., min_length=20, max_length=32)
    event_type: Literal["check_in", "check_out"]
    recognition_method: Literal["manual_id", "teacher_confirm", "rfid", "mock"]
    device_id: str = Field(..., min_length=1, max_length=127)


class SyncBatchIn(BaseModel):
    events: List[AttendanceEventIn] = Field(..., min_length=1, max_length=100)


class RejectedItem(BaseModel):
    event_id: str
    reason: str


class SyncBatchOut(BaseModel):
    acknowledged_ids: List[str]
    accepted_count: int
    duplicate_count: int
    rejected: List[RejectedItem]


class AttendanceEventOut(BaseModel):
    event_id: str
    student_id: str
    display_name: str = ""
    class_name: str = ""
    event_timestamp_utc: str
    event_timestamp_local: str
    display_tz: str
    event_type: str
    recognition_method: str
    device_id: str
    received_at_utc: str


class SyncSummaryOut(BaseModel):
    total_events: int
    unique_students: int
    unique_devices: int
    last_received_at_utc: Optional[str]
    display_tz: str


class DeviceSummaryOut(BaseModel):
    device_id: str
    event_count: int
    last_event_utc: str
    last_event_local: str
    last_received_at_utc: str
