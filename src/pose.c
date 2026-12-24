#include "ck.h"

/* Rest poses in cat units: a paw is about 2.5 across, the ground is y = 0,
 * x is forward and z is the cat's right. Angles are radians. Everything
 * between two poses is computed, so there is no frame list. */
static const float poses[CK_POSE_COUNT][P_COUNT] = {
    [CK_POSE_STAND] = {
        [P_HIP_X] = -9.5f, [P_HIP_Y] = 17.0f, [P_CHEST_X] = 8.5f, [P_CHEST_Y] = 17.0f, [P_ARCH] = 0.6f,
        [P_GIRTH] = 1.0f, [P_HEAD_X] = 16.0f, [P_HEAD_Y] = 25.4f, [P_YAW] = 0.95f,
        [P_FL_X] = 9.6f, [P_FL_Z] = -4.0f, [P_FR_X] = 7.6f, [P_FR_Z] = 4.0f,
        [P_HL_X] = -11.0f, [P_HL_Z] = -4.2f, [P_HR_X] = -10.0f, [P_HR_Z] = 4.2f,
        [P_TAIL_UP] = 0.9f, [P_TAIL_CURL] = 1.1f, [P_TAIL_HOOK] = -1.6f, [P_LID] = 1.0f, [P_PUPIL] = 0.45f},
    [CK_POSE_SIT] = {
        [P_HIP_X] = -5.5f, [P_HIP_Y] = 8.6f, [P_CHEST_X] = 3.2f, [P_CHEST_Y] = 17.6f, [P_ARCH] = 1.6f,
        [P_GIRTH] = 1.0f, [P_HEAD_X] = 6.4f, [P_HEAD_Y] = 28.4f, [P_YAW] = 0.25f,
        [P_FL_X] = 6.4f, [P_FL_Z] = -2.7f, [P_FR_X] = 6.8f, [P_FR_Z] = 2.7f,
        [P_HL_X] = 1.6f, [P_HL_Z] = -7.0f, [P_HR_X] = 1.6f, [P_HR_Z] = 7.0f, [P_HOCK] = 1.0f,
        [P_TAIL_UP] = -0.75f, [P_TAIL_CURL] = 0.95f, [P_TAIL_YAW] = 0.9f, [P_TAIL_SWEEP] = 2.3f,
        [P_LID] = 1.0f, [P_PUPIL] = 0.4f},
    [CK_POSE_LOAF] = {
        [P_HIP_X] = -7.5f, [P_HIP_Y] = 8.8f, [P_CHEST_X] = 5.5f, [P_CHEST_Y] = 9.2f, [P_ARCH] = 1.4f,
        [P_GIRTH] = 1.16f, [P_HEAD_X] = 11.0f, [P_HEAD_Y] = 19.2f, [P_YAW] = 0.55f,
        [P_FL_X] = 9.0f, [P_FL_Y] = 1.2f, [P_FL_Z] = -3.4f, [P_FR_X] = 9.4f, [P_FR_Y] = 1.2f, [P_FR_Z] = 3.4f,
        [P_HL_X] = -4.5f, [P_HL_Z] = -7.0f, [P_HR_X] = -4.5f, [P_HR_Z] = 7.0f, [P_HOCK] = 1.0f,
        [P_TAIL_UP] = -0.75f, [P_TAIL_CURL] = 0.85f, [P_TAIL_YAW] = 1.0f, [P_TAIL_SWEEP] = 2.2f,
        [P_LID] = 0.55f, [P_PUPIL] = 0.25f},
    [CK_POSE_CURL] = {
        [P_HIP_X] = -7.5f, [P_HIP_Y] = 7.2f, [P_HIP_Z] = 1.5f, [P_CHEST_X] = 7.0f, [P_CHEST_Y] = 6.8f, [P_CHEST_Z] = 0.5f,
        [P_ARCH] = 1.2f, [P_BEND] = -9.0f, [P_GIRTH] = 1.06f,
        [P_HEAD_X] = 7.5f, [P_HEAD_Y] = 7.6f, [P_HEAD_Z] = 9.5f, [P_YAW] = 1.75f, [P_PITCH] = -0.35f, [P_TILT] = 0.25f,
        [P_FL_X] = 9.0f, [P_FL_Y] = 1.0f, [P_FL_Z] = 7.0f, [P_FR_X] = 5.0f, [P_FR_Y] = 1.0f, [P_FR_Z] = 9.5f,
        [P_HL_X] = -2.0f, [P_HL_Z] = 8.0f, [P_HR_X] = -4.0f, [P_HR_Z] = 9.5f, [P_HOCK] = 1.0f,
        [P_TAIL_UP] = -0.55f, [P_TAIL_CURL] = 0.62f, [P_TAIL_YAW] = 1.35f, [P_TAIL_SWEEP] = 2.1f,
        [P_LID] = 0.0f, [P_PUPIL] = 0.2f, [P_EAR_L] = -0.1f, [P_EAR_R] = -0.1f},
    [CK_POSE_FLOP] = {
        [P_HIP_X] = -10.0f, [P_HIP_Y] = 6.6f, [P_CHEST_X] = 7.5f, [P_CHEST_Y] = 6.8f, [P_ARCH] = -0.4f, [P_BEND] = -2.0f,
        [P_GIRTH] = 0.98f, [P_ROLL] = 1.25f, [P_HEAD_X] = 16.5f, [P_HEAD_Y] = 11.0f, [P_HEAD_Z] = 1.0f,
        [P_YAW] = 1.2f, [P_TILT] = 0.45f,
        [P_FL_X] = 17.0f, [P_FL_Y] = 1.2f, [P_FL_Z] = 11.0f, [P_FR_X] = 12.0f, [P_FR_Y] = 1.0f, [P_FR_Z] = 13.0f,
        [P_HL_X] = -13.0f, [P_HL_Y] = 1.0f, [P_HL_Z] = 14.0f, [P_HR_X] = -7.0f, [P_HR_Y] = 1.0f, [P_HR_Z] = 14.0f,
        [P_TAIL_UP] = -0.5f, [P_TAIL_CURL] = 0.6f, [P_TAIL_YAW] = 0.35f, [P_TAIL_SWEEP] = 0.9f,
        [P_LID] = 0.5f, [P_PUPIL] = 0.3f},
    [CK_POSE_CROUCH] = {
        [P_HIP_X] = -9.5f, [P_HIP_Y] = 12.4f, [P_CHEST_X] = 7.5f, [P_CHEST_Y] = 9.4f, [P_ARCH] = 0.6f,
        [P_GIRTH] = 0.96f, [P_HEAD_X] = 17.0f, [P_HEAD_Y] = 14.5f, [P_YAW] = 0.5f,
        [P_FL_X] = 11.0f, [P_FL_Z] = -4.6f, [P_FR_X] = 13.0f, [P_FR_Z] = 4.6f,
        [P_HL_X] = -8.0f, [P_HL_Z] = -5.4f, [P_HR_X] = -7.0f, [P_HR_Z] = 5.4f, [P_HOCK] = 0.35f,
        [P_TAIL_UP] = -0.35f, [P_TAIL_CURL] = 0.9f, [P_TAIL_HOOK] = 0.3f, [P_EAR_L] = 0.5f, [P_EAR_R] = 0.5f,
        [P_LID] = 1.0f, [P_PUPIL] = 1.0f},
    [CK_POSE_STRETCH] = {
        [P_HIP_X] = -9.0f, [P_HIP_Y] = 18.6f, [P_CHEST_X] = 8.0f, [P_CHEST_Y] = 8.8f, [P_ARCH] = -1.8f,
        [P_GIRTH] = 0.95f, [P_HEAD_X] = 16.0f, [P_HEAD_Y] = 14.4f, [P_YAW] = 0.55f, [P_PITCH] = 0.25f,
        [P_FL_X] = 23.0f, [P_FL_Z] = -4.4f, [P_FR_X] = 24.0f, [P_FR_Z] = 4.4f,
        [P_HL_X] = -11.0f, [P_HL_Z] = -4.4f, [P_HR_X] = -10.0f, [P_HR_Z] = 4.4f,
        [P_TAIL_UP] = 1.35f, [P_TAIL_CURL] = 0.7f, [P_TAIL_HOOK] = -1.2f, [P_EAR_L] = -0.3f, [P_EAR_R] = -0.3f,
        [P_LID] = 0.0f, [P_PUPIL] = 0.3f},
    [CK_POSE_ARCH] = {
        [P_HIP_X] = -6.5f, [P_HIP_Y] = 18.6f, [P_CHEST_X] = 6.0f, [P_CHEST_Y] = 17.8f, [P_ARCH] = 7.0f,
        [P_GIRTH] = 1.04f, [P_HEAD_X] = 13.5f, [P_HEAD_Y] = 23.5f, [P_YAW] = 0.9f, [P_PITCH] = -0.1f,
        [P_FL_X] = 5.0f, [P_FL_Z] = -3.6f, [P_FR_X] = 7.0f, [P_FR_Z] = 3.6f,
        [P_HL_X] = -6.5f, [P_HL_Z] = -3.8f, [P_HR_X] = -4.5f, [P_HR_Z] = 3.8f,
        [P_TAIL_UP] = 1.15f, [P_TAIL_CURL] = 0.7f, [P_TAIL_HOOK] = 0.2f, [P_PUFF] = 1.0f,
        [P_EAR_L] = -1.0f, [P_EAR_R] = -1.0f, [P_LID] = 1.0f, [P_PUPIL] = 1.0f},
    [CK_POSE_LEAP] = {
        [P_HIP_X] = -11.0f, [P_HIP_Y] = 14.0f, [P_CHEST_X] = 9.5f, [P_CHEST_Y] = 18.0f, [P_ARCH] = -0.4f,
        [P_GIRTH] = 0.92f, [P_HEAD_X] = 18.5f, [P_HEAD_Y] = 24.5f, [P_YAW] = 0.5f,
        [P_FL_X] = 24.0f, [P_FL_Y] = 15.0f, [P_FL_Z] = -4.0f, [P_FR_X] = 25.0f, [P_FR_Y] = 17.0f, [P_FR_Z] = 4.0f,
        [P_HL_X] = -23.0f, [P_HL_Y] = 4.0f, [P_HL_Z] = -3.8f, [P_HR_X] = -22.0f, [P_HR_Y] = 3.0f, [P_HR_Z] = 3.8f,
        [P_TAIL_UP] = 0.35f, [P_TAIL_CURL] = 0.4f, [P_TAIL_HOOK] = -0.5f, [P_EAR_L] = 0.4f, [P_EAR_R] = 0.4f,
        [P_LID] = 1.0f, [P_PUPIL] = 1.0f},
    [CK_POSE_TUCK] = {
        [P_HIP_X] = -7.5f, [P_HIP_Y] = 15.0f, [P_CHEST_X] = 7.0f, [P_CHEST_Y] = 14.5f, [P_ARCH] = 2.6f,
        [P_GIRTH] = 1.0f, [P_HEAD_X] = 14.5f, [P_HEAD_Y] = 21.0f, [P_YAW] = 0.6f, [P_PITCH] = -0.2f,
        [P_FL_X] = 13.0f, [P_FL_Y] = 4.0f, [P_FL_Z] = -4.0f, [P_FR_X] = 14.0f, [P_FR_Y] = 3.0f, [P_FR_Z] = 4.0f,
        [P_HL_X] = -2.0f, [P_HL_Y] = 4.0f, [P_HL_Z] = -4.4f, [P_HR_X] = -1.0f, [P_HR_Y] = 3.0f, [P_HR_Z] = 4.4f,
        [P_TAIL_UP] = 0.8f, [P_TAIL_CURL] = 0.6f, [P_TAIL_HOOK] = -0.4f, [P_LID] = 1.0f, [P_PUPIL] = 0.8f},
};

void ck_pose_get(ck_pose_id id, ck_pose* out) {
    if ((unsigned)id >= CK_POSE_COUNT) id = CK_POSE_SIT;
    for (int i = 0; i < P_COUNT; i++) out->v[i] = poses[id][i];
}

const char* ck_pose_name(ck_pose_id id) {
    static const char* const names[CK_POSE_COUNT] = {
        "stand", "sit", "loaf", "curl", "flop", "crouch", "stretch", "arch", "leap", "tuck"};
    return (unsigned)id < CK_POSE_COUNT ? names[id] : "";
}
