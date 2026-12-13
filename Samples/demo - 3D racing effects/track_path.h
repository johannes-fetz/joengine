/* Made by make_scene.py: do not edit (the loop of the car, the cameras of the replay, the lamps) */

#define TRACK_POINTS            (24)
#define REPLAY_CAMERAS          (4)
#define CAMERA_LOOK_HEIGHT      (8)
#define SCENE_LAMPS             (6)

/** @brief The points of the loop of the car (x, z: jo_fixed) */
static const int           track_points[TRACK_POINTS][2] =
{
    {0, 0},
    {4410111, 4259840},
    {8519680, 7378259},
    {12048647, 8519680},
    {14756519, 7378259},
    {16458758, 4259840},
    {17039360, 0},
    {16458758, -4259840},
    {14756519, -7378259},
    {12048647, -8519680},
    {8519680, -7378259},
    {4410111, -4259840},
    {0, 0},
    {-4410111, 4259840},
    {-8519680, 7378259},
    {-12048647, 8519680},
    {-14756519, 7378259},
    {-16458758, 4259840},
    {-17039360, 0},
    {-16458758, -4259840},
    {-14756519, -7378259},
    {-12048647, -8519680},
    {-8519680, -7378259},
    {-4410111, -4259840},
};

/** @brief The places of the cameras of the replay (x, z, height: units) */
static const short          replay_cameras[REPLAY_CAMERAS][3] =
{
    {390, -90, 45},
    {-380, 120, 100},
    {-200, -260, 110},
    {200, 260, 45},
};

/** @brief The camera that films the car at each point of the loop */
static const unsigned char  track_cameras[TRACK_POINTS] =
{
    2, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2
};

/** @brief The middles of the glasses of the lamps (x, y, z: units): their halos (jo_mesh.emitters()) */
static const short          lamp_places[SCENE_LAMPS][3] =
{
    {-406, -66, -309},
    {406, -66, -309},
    {-406, -66, 309},
    {406, -66, 309},
    {-422, -66, 0},
    {422, -66, 0},
};
