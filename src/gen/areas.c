/* areas.c — Area generators: ruins, mazes, caves. */
#include "gen_internal.h"

/* ---- ruins -------------------------------------------------------------- */
EditResult gen_ruin(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float decay, uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    uint32_t s = seed_init(seed);
    int broken = wall == TER_WOOD_WALL ? TER_WOOD_WALL_BROKEN : TER_STONE_WALL_BROKEN;
    if (floor >= 0)
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
                if (region_in_bounds(x, y) && frand(&s) > decay * 0.6f) edit_put(r, x, y, floor);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!region_in_bounds(x, y)) continue;
            bool edge = x == x0 || x == x1 || y == y0 || y == y1;
            float v = frand(&s);
            if (edge) {
                r->feature[y][x] = TERRAIN_NONE;
                if (v > decay) edit_put(r, x, y, wall);
                else if (v > decay * 0.45f) edit_put(r, x, y, broken);
                else if (v > decay * 0.2f) edit_put(r, x, y, TER_RUBBLE);
            } else if (v < decay * 0.18f) {
                edit_put(r, x, y, TER_RUBBLE);
            }
        }
    return EDIT_OK;
}

/* ---- maze ---------------------------------------------------------------- */
EditResult gen_maze(Region *r, int x0, int y0, int x1, int y1, int cell, int wall, int floor, float braid,
                    DoorSide entrance, uint32_t seed, int *goal_x, int *goal_y, int *ent_x, int *ent_y)
{
    order_rect(&x0, &y0, &x1, &y1);
    if (cell < 2) cell = 2;
    int cw = (x1 - x0) / cell, ch = (y1 - y0) / cell;
    if (cw < 2 || ch < 2 || cw * ch > 1024) return EDIT_ERR_BAD_ARG;
    uint32_t s = seed_init(seed);
    int gw = cw * cell + 1, gh = ch * cell + 1;
    static bool walls[REGION_H + 1][REGION_W + 1];
    static bool seen[64][64];
    static int st[4096][2];
    for (int j = 0; j < gh; j++)
        for (int i = 0; i < gw; i++) walls[j][i] = true;
    memset(seen, 0, sizeof seen);
#define OPEN_CELL(cx, cy)                                                       \
    for (int j_ = 1; j_ < cell; j_++)                                           \
        for (int i_ = 1; i_ < cell; i_++) walls[(cy) * cell + j_][(cx) * cell + i_] = false;
    int top = 0;
    st[top][0] = 0; st[top][1] = 0; top++;
    seen[0][0] = true;
    OPEN_CELL(0, 0);
    while (top) {
        int cx = st[top - 1][0], cy = st[top - 1][1];
        int opts[4][2], no = 0;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int i = 0; i < 4; i++) {
            int nx = cx + D[i][0], ny = cy + D[i][1];
            if (nx >= 0 && ny >= 0 && nx < cw && ny < ch && !seen[ny][nx]) { opts[no][0] = nx; opts[no][1] = ny; no++; }
        }
        if (!no) { top--; continue; }
        int k = irand(&s, 0, no - 1), nx = opts[k][0], ny = opts[k][1];
        seen[ny][nx] = true;
        OPEN_CELL(nx, ny);
        for (int q = 1; q < cell; q++) {
            if (nx != cx) walls[cy * cell + q][IMAX(cx, nx) * cell] = false;
            else walls[IMAX(cy, ny) * cell][cx * cell + q] = false;
        }
        st[top][0] = nx; st[top][1] = ny; top++;
    }
#undef OPEN_CELL
    for (int j = 1; j < gh - 1; j++)
        for (int i = 1; i < gw - 1; i++) {
            bool seg = (i % cell == 0) != (j % cell == 0);
            if (walls[j][i] && seg && frand(&s) < braid) walls[j][i] = false;
        }
    /* goal = centre cell; entrance = border cell farthest from it (BFS over cells) */
    int gcx = cw / 2, gcy = ch / 2;
    static int dist[64][64];
    for (int j = 0; j < ch; j++)
        for (int i = 0; i < cw; i++) dist[j][i] = -1;
    static int q[4096][2];
    int qh = 0, qt = 0;
    q[qt][0] = gcx; q[qt][1] = gcy; qt++;
    dist[gcy][gcx] = 0;
    while (qh < qt) {
        int cx = q[qh][0], cy = q[qh][1];
        qh++;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int i = 0; i < 4; i++) {
            int nx = cx + D[i][0], ny = cy + D[i][1];
            if (nx < 0 || ny < 0 || nx >= cw || ny >= ch || dist[ny][nx] >= 0) continue;
            int wx = D[i][0] ? IMAX(cx, nx) * cell : cx * cell + cell / 2;
            int wy = D[i][0] ? cy * cell + cell / 2 : IMAX(cy, ny) * cell;
            if (walls[wy][wx]) continue;
            dist[ny][nx] = dist[cy][cx] + 1;
            q[qt][0] = nx; q[qt][1] = ny; qt++;
        }
    }
    int best = -1, ex = 0, ey = 0, eside = 0;
    for (int j = 0; j < ch; j++)
        for (int i = 0; i < cw; i++) {
            int sides[4] = { j == 0, j == ch - 1, i == 0, i == cw - 1 }; /* n s w e */
            for (int sd = 0; sd < 4; sd++) {
                if (!sides[sd]) continue;
                DoorSide want = sd == 0 ? DOOR_N : sd == 1 ? DOOR_S : sd == 2 ? DOOR_W : DOOR_E;
                if (entrance != DOOR_AUTO && entrance != want) continue;
                if (dist[j][i] > best) { best = dist[j][i]; ex = i; ey = j; eside = sd; }
            }
        }
    int ox, oy; /* opening on the outer wall */
    if (eside == 0) { ox = ex * cell + cell / 2; oy = 0; }
    else if (eside == 1) { ox = ex * cell + cell / 2; oy = gh - 1; }
    else if (eside == 2) { ox = 0; oy = ey * cell + cell / 2; }
    else { ox = gw - 1; oy = ey * cell + cell / 2; }
    walls[oy][ox] = false;
    for (int j = 0; j < gh; j++)
        for (int i = 0; i < gw; i++) {
            int x = x0 + i, y = y0 + j;
            if (!region_in_bounds(x, y)) continue;
            r->feature[y][x] = TERRAIN_NONE;
            if (floor >= 0) edit_put(r, x, y, floor);
            if (walls[j][i]) edit_put(r, x, y, wall);
        }
    if (goal_x) *goal_x = x0 + gcx * cell + cell / 2;
    if (goal_y) *goal_y = y0 + gcy * cell + cell / 2;
    if (ent_x) *ent_x = x0 + ox;
    if (ent_y) *ent_y = y0 + oy;
    return EDIT_OK;
}

/* ---- caves --------------------------------------------------------------- */
EditResult gen_cave(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float fill, int steps,
                    uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    x0 = IMAX(x0, 0); y0 = IMAX(y0, 0); x1 = IMIN(x1, REGION_W - 1); y1 = IMIN(y1, REGION_H - 1);
    uint32_t s = seed_init(seed);
    static bool m[REGION_H][REGION_W], n2[REGION_H][REGION_W];
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            m[y][x] = (x == x0 || y == y0 || x == x1 || y == y1) ? true : frand(&s) < fill;
    for (int it = 0; it < steps; it++) {
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                int c = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || m[ny][nx]) c++;
                    }
                bool edge = x == x0 || y == y0 || x == x1 || y == y1;
                n2[y][x] = edge || c >= 5; /* classic 4-5 rule (count includes the cell) */
            }
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) m[y][x] = n2[y][x];
    }
    /* keep the largest open area */
    static int lab[REGION_H][REGION_W];
    static int16_t st[REGION_W * REGION_H][2];
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) lab[y][x] = 0;
    int nl = 0, best = 0, best_n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (m[y][x] || lab[y][x]) continue;
            nl++;
            int top = 0, cnt = 0;
            st[top][0] = (int16_t)x; st[top][1] = (int16_t)y; top++;
            lab[y][x] = nl;
            while (top) {
                top--;
                int px = st[top][0], py = st[top][1];
                cnt++;
                static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int i = 0; i < 4; i++) {
                    int nx = px + D[i][0], ny = py + D[i][1];
                    if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || m[ny][nx] || lab[ny][nx]) continue;
                    lab[ny][nx] = nl;
                    st[top][0] = (int16_t)nx; st[top][1] = (int16_t)ny; top++;
                }
            }
            if (cnt > best_n) { best_n = cnt; best = nl; }
        }
    /* ragged outside: solid rock near the area's edge (and away from the cave)
     * is left as it was, by a smooth random depth of 0-4 tiles, so the rock
     * mass doesn't end in a straight-edged box (edges on the map border stay) */
    static float jag[REGION_H][REGION_W];
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) jag[y][x] = frand(&s);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            bool solid = m[y][x] || lab[y][x] != best;
            if (solid) {
                int d = 1 << 20;
                if (x0 > 0) d = IMIN(d, x - x0);
                if (y0 > 0) d = IMIN(d, y - y0);
                if (x1 < REGION_W - 1) d = IMIN(d, x1 - x);
                if (y1 < REGION_H - 1) d = IMIN(d, y1 - y);
                float t = 0;
                int nt = 0;
                bool near_open = false;
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx < x0 || ny < y0 || nx > x1 || ny > y1) continue;
                        t += jag[ny][nx]; nt++;
                        if (!m[ny][nx] && lab[ny][nx] == best) near_open = true;
                    }
                t = nt ? t / (float)nt : 0.5f; /* smoothed, ~0.3..0.7 */
                if (!near_open && (float)d < (t - 0.3f) * 10.0f) continue;
            }
            r->feature[y][x] = TERRAIN_NONE;
            if (floor >= 0) edit_put(r, x, y, floor);
            if (solid) edit_put(r, x, y, wall);
        }
    return EDIT_OK;
}
