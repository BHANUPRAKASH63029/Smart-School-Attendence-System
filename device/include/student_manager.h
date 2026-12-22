#ifndef SSA_STUDENT_MANAGER_H
#define SSA_STUDENT_MANAGER_H

#include "models.h"
#include <stddef.h>

int student_manager_init(void);
void student_manager_shutdown(void);
const char *student_manager_status(void);

ssa_status_t student_manager_register(const char *student_id, const char *display_name, const char *class_name, const char *admission_number);
ssa_status_t student_manager_get(const char *student_id, student_record_t *out_student);
ssa_status_t student_manager_list(int include_inactive, student_record_t *out_items, size_t max_items, size_t *out_count);
ssa_status_t student_manager_update(const char *student_id, const char *new_display_name, const char *new_class_name, const char *new_admission_number);
ssa_status_t student_manager_set_active(const char *student_id, int active_status);

#endif
