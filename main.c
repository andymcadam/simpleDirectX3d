#define COBJMACROS
#include <windows.h>
#include <windowsx.h>
#include <d3d9.h>
#include <math.h>
#include <string.h>

#pragma comment(lib, "d3d9.lib")

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

typedef struct Vertex {
    float x, y, z;
    float u, v;
} Vertex;

#define FVF_VERTEX (D3DFVF_XYZ | D3DFVF_TEX1)

typedef struct StarVertex {
    float x, y, z;
    DWORD color;
} StarVertex;

#define FVF_STAR (D3DFVF_XYZ | D3DFVF_DIFFUSE)

static IDirect3D9* g_d3d = NULL;
static IDirect3DDevice9* g_device = NULL;
static IDirect3DVertexBuffer9* g_floorVb = NULL;
static IDirect3DIndexBuffer9* g_floorIb = NULL;
static IDirect3DVertexBuffer9* g_wallVb = NULL;
static IDirect3DIndexBuffer9* g_wallIb = NULL;
static IDirect3DVertexBuffer9* g_starVb = NULL;
static IDirect3DTexture9* g_floorTexture = NULL;
static IDirect3DTexture9* g_wallTexture = NULL;
static UINT g_floorVertexCount = 0;
static UINT g_floorPrimitiveCount = 0;
static UINT g_wallVertexCount = 0;
static UINT g_wallPrimitiveCount = 0;
static UINT g_starCount = 0;

static float g_camYaw = 0.0f;
static float g_camPitch = 0.0f;
static BOOL g_isDragging = FALSE;
static int g_lastMouseX = 0;
static int g_lastMouseY = 0;
static BOOL g_keys[256] = {FALSE};
static float g_cameraX = 0.0f;
static float g_cameraY = 0.8f;
static float g_cameraZ = 0.0f;
static LARGE_INTEGER g_freq = {0};
static LARGE_INTEGER g_prev = {0};
static UINT g_clientWidth = 960;
static UINT g_clientHeight = 640;

#define MAZE_ROWS 11
#define MAZE_COLS 11
#define MAZE_CELL_SIZE 2.0f
#define MAZE_WALL_HEIGHT 2.2f

static const char* g_maze[MAZE_ROWS] = {
    "###########",
    "#....#....#",
    "#.##.#.##.#",
    "#.#..#..#.#",
    "#.#.###.#.#",
    "#.#.....#.#",
    "#.#####.#.#",
    "#.....#...#",
    "###.#.###.#",
    "#...#.....#",
    "###########"
};

static float g_mazeOriginX = 0.0f;
static float g_mazeOriginZ = 0.0f;

static DWORD g_rngState = 0x1234ABCDu;
static float g_lightDirX = 0.65f;
static float g_lightDirY = -1.0f;
static float g_lightDirZ = 0.35f;

typedef struct Mat4 {
    float m[4][4];
} Mat4;

typedef struct Vec3 {
    float x, y, z;
} Vec3;

static Mat4 mat_identity(void) {
    Mat4 out = {0};
    out.m[0][0] = 1.0f;
    out.m[1][1] = 1.0f;
    out.m[2][2] = 1.0f;
    out.m[3][3] = 1.0f;
    return out;
}

static Mat4 mat_mul(const Mat4* a, const Mat4* b) {
    Mat4 out = {0};
    int r, c, k;
    for (r = 0; r < 4; ++r) {
        for (c = 0; c < 4; ++c) {
            for (k = 0; k < 4; ++k) {
                out.m[r][c] += a->m[r][k] * b->m[k][c];
            }
        }
    }
    return out;
}

static Mat4 mat_rotation_y(float radians) {
    Mat4 out = mat_identity();
    float c = cosf(radians);
    float s = sinf(radians);

    out.m[0][0] = c;
    out.m[0][2] = s;
    out.m[2][0] = -s;
    out.m[2][2] = c;
    return out;
}

static Mat4 mat_rotation_x(float radians) {
    Mat4 out = mat_identity();
    float c = cosf(radians);
    float s = sinf(radians);

    out.m[1][1] = c;
    out.m[1][2] = -s;
    out.m[2][1] = s;
    out.m[2][2] = c;
    return out;
}

static Mat4 mat_translation(float x, float y, float z) {
    Mat4 out = mat_identity();
    out.m[3][0] = x;
    out.m[3][1] = y;
    out.m[3][2] = z;
    return out;
}

static Mat4 mat_perspective_fov_lh(float fovY, float aspect, float zn, float zf) {
    Mat4 out = {0};
    float yScale = 1.0f / tanf(fovY * 0.5f);
    float xScale = yScale / aspect;

    out.m[0][0] = xScale;
    out.m[1][1] = yScale;
    out.m[2][2] = zf / (zf - zn);
    out.m[2][3] = 1.0f;
    out.m[3][2] = (-zn * zf) / (zf - zn);
    return out;
}

static Mat4 mat_shadow_y_plane(float lightDirX, float lightDirY, float lightDirZ, float planeY, float biasY) {
    Mat4 out = mat_identity();
    float kx;
    float kz;

    if (fabsf(lightDirY) < 0.0001f) {
        lightDirY = -0.0001f;
    }

    kx = -lightDirX / lightDirY;
    kz = -lightDirZ / lightDirY;

    out.m[0][0] = 1.0f;
    out.m[1][0] = kx;
    out.m[2][0] = 0.0f;
    out.m[3][0] = -kx * planeY;

    out.m[0][1] = 0.0f;
    out.m[1][1] = 0.0f;
    out.m[2][1] = 0.0f;
    out.m[3][1] = planeY + biasY;

    out.m[0][2] = 0.0f;
    out.m[1][2] = kz;
    out.m[2][2] = 1.0f;
    out.m[3][2] = -kz * planeY;

    out.m[0][3] = 0.0f;
    out.m[1][3] = 0.0f;
    out.m[2][3] = 0.0f;
    out.m[3][3] = 1.0f;

    return out;
}

static float vec3_dot(Vec3 a, Vec3 b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

static Vec3 vec3_cross(Vec3 a, Vec3 b) {
    Vec3 out;
    out.x = (a.y * b.z) - (a.z * b.y);
    out.y = (a.z * b.x) - (a.x * b.z);
    out.z = (a.x * b.y) - (a.y * b.x);
    return out;
}

static Vec3 vec3_normalize(Vec3 v) {
    float len = sqrtf((v.x * v.x) + (v.y * v.y) + (v.z * v.z));
    if (len > 0.000001f) {
        v.x /= len;
        v.y /= len;
        v.z /= len;
    }
    return v;
}

static Mat4 mat_look_to_lh(Vec3 eye, Vec3 dir, Vec3 up) {
    Mat4 out;
    Vec3 zaxis = vec3_normalize(dir);
    Vec3 xaxis = vec3_normalize(vec3_cross(up, zaxis));
    Vec3 yaxis = vec3_cross(zaxis, xaxis);

    out = mat_identity();
    out.m[0][0] = xaxis.x;
    out.m[1][0] = xaxis.y;
    out.m[2][0] = xaxis.z;
    out.m[3][0] = -vec3_dot(xaxis, eye);

    out.m[0][1] = yaxis.x;
    out.m[1][1] = yaxis.y;
    out.m[2][1] = yaxis.z;
    out.m[3][1] = -vec3_dot(yaxis, eye);

    out.m[0][2] = zaxis.x;
    out.m[1][2] = zaxis.y;
    out.m[2][2] = zaxis.z;
    out.m[3][2] = -vec3_dot(zaxis, eye);

    return out;
}

static Vertex make_vertex(float x, float y, float z, float u, float v) {
    Vertex out;
    out.x = x;
    out.y = y;
    out.z = z;
    out.u = u;
    out.v = v;
    return out;
}

static StarVertex make_star_vertex(float x, float y, float z, DWORD color) {
    StarVertex out;
    out.x = x;
    out.y = y;
    out.z = z;
    out.color = color;
    return out;
}

static DWORD rng_next(void) {
    g_rngState = (1664525u * g_rngState) + 1013904223u;
    return g_rngState;
}

static float rng_float01(void) {
    return (float)(rng_next() & 0x00FFFFFFu) / (float)0x01000000u;
}

static int add_quad(
    Vertex* vertices,
    WORD* indices,
    UINT* vCount,
    UINT* iCount,
    UINT maxVertices,
    UINT maxIndices,
    Vertex v0,
    Vertex v1,
    Vertex v2,
    Vertex v3
) {
    WORD base;
    if ((*vCount + 4) > maxVertices || (*iCount + 6) > maxIndices) {
        return 0;
    }

    base = (WORD)(*vCount);
    vertices[(*vCount)++] = v0;
    vertices[(*vCount)++] = v1;
    vertices[(*vCount)++] = v2;
    vertices[(*vCount)++] = v3;

    indices[(*iCount)++] = (WORD)(base + 0);
    indices[(*iCount)++] = (WORD)(base + 1);
    indices[(*iCount)++] = (WORD)(base + 2);
    indices[(*iCount)++] = (WORD)(base + 0);
    indices[(*iCount)++] = (WORD)(base + 2);
    indices[(*iCount)++] = (WORD)(base + 3);
    return 1;
}

static int maze_is_wall_cell(int row, int col) {
    if (row < 0 || row >= MAZE_ROWS || col < 0 || col >= MAZE_COLS) {
        return 1;
    }
    return g_maze[row][col] == '#';
}

static int maze_is_blocked(float x, float z) {
    int col = (int)floorf((x - g_mazeOriginX) / MAZE_CELL_SIZE);
    int row = (int)floorf((z - g_mazeOriginZ) / MAZE_CELL_SIZE);
    return maze_is_wall_cell(row, col);
}

static void reset_camera_start(void) {
    g_cameraX = g_mazeOriginX + (1.5f * MAZE_CELL_SIZE);
    g_cameraY = 0.8f;
    g_cameraZ = g_mazeOriginZ + (1.5f * MAZE_CELL_SIZE);
    g_camYaw = 0.0f;
    g_camPitch = 0.0f;
}

static void cleanup_d3d(void) {
    if (g_floorTexture) {
        IDirect3DTexture9_Release(g_floorTexture);
        g_floorTexture = NULL;
    }
    if (g_wallTexture) {
        IDirect3DTexture9_Release(g_wallTexture);
        g_wallTexture = NULL;
    }
    if (g_floorIb) {
        IDirect3DIndexBuffer9_Release(g_floorIb);
        g_floorIb = NULL;
    }
    if (g_wallIb) {
        IDirect3DIndexBuffer9_Release(g_wallIb);
        g_wallIb = NULL;
    }
    if (g_floorVb) {
        IDirect3DVertexBuffer9_Release(g_floorVb);
        g_floorVb = NULL;
    }
    if (g_wallVb) {
        IDirect3DVertexBuffer9_Release(g_wallVb);
        g_wallVb = NULL;
    }
    if (g_starVb) {
        IDirect3DVertexBuffer9_Release(g_starVb);
        g_starVb = NULL;
    }
    if (g_device) {
        IDirect3DDevice9_Release(g_device);
        g_device = NULL;
    }
    if (g_d3d) {
        IDirect3D9_Release(g_d3d);
        g_d3d = NULL;
    }
}

static HRESULT create_procedural_textures(void) {
    const int texSize = 64;
    HRESULT hr;
    D3DLOCKED_RECT locked;
    int y, x;

    hr = IDirect3DDevice9_CreateTexture(
        g_device,
        texSize,
        texSize,
        1,
        0,
        D3DFMT_A8R8G8B8,
        D3DPOOL_MANAGED,
        &g_wallTexture,
        NULL
    );
    if (FAILED(hr)) {
        return hr;
    }

    hr = IDirect3DTexture9_LockRect(g_wallTexture, 0, &locked, NULL, 0);
    if (FAILED(hr)) {
        return hr;
    }

    for (y = 0; y < texSize; ++y) {
        DWORD* row = (DWORD*)((BYTE*)locked.pBits + y * locked.Pitch);
        for (x = 0; x < texSize; ++x) {
            int base = 112 + (int)(rng_float01() * 48.0f);
            int grain = ((x * 7 + y * 13) & 15) - 8;
            int r = base + grain;
            int g = base + grain;
            int b = base + grain;
            if (r < 60) r = 60;
            if (g < 60) g = 60;
            if (b < 60) b = 60;
            if (r > 180) r = 180;
            if (g > 180) g = 180;
            if (b > 180) b = 180;
            row[x] = D3DCOLOR_XRGB(r, g, b);
        }
    }

    IDirect3DTexture9_UnlockRect(g_wallTexture, 0);

    hr = IDirect3DDevice9_CreateTexture(
        g_device,
        texSize,
        texSize,
        1,
        0,
        D3DFMT_A8R8G8B8,
        D3DPOOL_MANAGED,
        &g_floorTexture,
        NULL
    );
    if (FAILED(hr)) {
        return hr;
    }

    hr = IDirect3DTexture9_LockRect(g_floorTexture, 0, &locked, NULL, 0);
    if (FAILED(hr)) {
        return hr;
    }

    for (y = 0; y < texSize; ++y) {
        DWORD* row = (DWORD*)((BYTE*)locked.pBits + y * locked.Pitch);
        for (x = 0; x < texSize; ++x) {
            int base = 92 + (int)(rng_float01() * 40.0f);
            int r = base + 28;
            int g = base;
            int b = base - 34;
            int blotch = (((x * 17) ^ (y * 29)) & 31) - 16;
            r += blotch / 3;
            g += blotch / 2;
            b += blotch / 2;
            if (r < 70) r = 70;
            if (g < 45) g = 45;
            if (b < 20) b = 20;
            if (r > 170) r = 170;
            if (g > 120) g = 120;
            if (b > 80) b = 80;
            row[x] = D3DCOLOR_XRGB(r, g, b);
        }
    }

    IDirect3DTexture9_UnlockRect(g_floorTexture, 0);
    return S_OK;
}

static HRESULT create_mesh_buffers(
    const Vertex* vertices,
    UINT vertexCount,
    const WORD* indices,
    UINT indexCount,
    IDirect3DVertexBuffer9** outVb,
    IDirect3DIndexBuffer9** outIb
) {
    HRESULT hr;
    void* vbData = NULL;
    void* ibData = NULL;

    hr = IDirect3DDevice9_CreateVertexBuffer(
        g_device,
        vertexCount * (UINT)sizeof(Vertex),
        0,
        FVF_VERTEX,
        D3DPOOL_MANAGED,
        outVb,
        NULL
    );
    if (FAILED(hr)) {
        return hr;
    }

    hr = IDirect3DVertexBuffer9_Lock(*outVb, 0, 0, &vbData, 0);
    if (FAILED(hr)) {
        return hr;
    }
    memcpy(vbData, vertices, vertexCount * sizeof(Vertex));
    IDirect3DVertexBuffer9_Unlock(*outVb);

    hr = IDirect3DDevice9_CreateIndexBuffer(
        g_device,
        indexCount * (UINT)sizeof(WORD),
        0,
        D3DFMT_INDEX16,
        D3DPOOL_MANAGED,
        outIb,
        NULL
    );
    if (FAILED(hr)) {
        return hr;
    }

    hr = IDirect3DIndexBuffer9_Lock(*outIb, 0, 0, &ibData, 0);
    if (FAILED(hr)) {
        return hr;
    }
    memcpy(ibData, indices, indexCount * sizeof(WORD));
    IDirect3DIndexBuffer9_Unlock(*outIb);

    return S_OK;
}

static HRESULT create_star_buffer(void) {
    enum { STAR_COUNT = 800 };
    StarVertex stars[STAR_COUNT];
    UINT i;
    HRESULT hr;
    void* vbData = NULL;

    for (i = 0; i < STAR_COUNT; ++i) {
        float theta = rng_float01() * (2.0f * (float)M_PI);
        float y = 0.08f + (rng_float01() * 0.92f);
        float radiusXZ = sqrtf(1.0f - (y * y));
        float distance = 70.0f + (rng_float01() * 20.0f);
        float x = cosf(theta) * radiusXZ * distance;
        float z = sinf(theta) * radiusXZ * distance;
        int brightness = 180 + (int)(rng_float01() * 75.0f);
        stars[i] = make_star_vertex(x, y * distance, z, D3DCOLOR_XRGB(brightness, brightness, brightness));
    }

    hr = IDirect3DDevice9_CreateVertexBuffer(
        g_device,
        STAR_COUNT * (UINT)sizeof(StarVertex),
        0,
        FVF_STAR,
        D3DPOOL_MANAGED,
        &g_starVb,
        NULL
    );
    if (FAILED(hr)) {
        return hr;
    }

    hr = IDirect3DVertexBuffer9_Lock(g_starVb, 0, 0, &vbData, 0);
    if (FAILED(hr)) {
        return hr;
    }
    memcpy(vbData, stars, sizeof(stars));
    IDirect3DVertexBuffer9_Unlock(g_starVb);

    g_starCount = STAR_COUNT;
    return S_OK;
}

static HRESULT create_maze_buffers(void) {
    enum { MAX_FLOOR_VERTICES = 2048, MAX_FLOOR_INDICES = 4096 };
    enum { MAX_WALL_VERTICES = 8192, MAX_WALL_INDICES = 12288 };
    Vertex floorVertices[MAX_FLOOR_VERTICES];
    WORD floorIndices[MAX_FLOOR_INDICES];
    UINT floorVCount = 0;
    UINT floorICount = 0;
    Vertex wallVertices[MAX_WALL_VERTICES];
    WORD wallIndices[MAX_WALL_INDICES];
    UINT wallVCount = 0;
    UINT wallICount = 0;
    HRESULT hr;
    int row;
    int col;

    g_mazeOriginX = -((float)MAZE_COLS * MAZE_CELL_SIZE) * 0.5f;
    g_mazeOriginZ = -((float)MAZE_ROWS * MAZE_CELL_SIZE) * 0.5f;

    for (row = 0; row < MAZE_ROWS; ++row) {
        for (col = 0; col < MAZE_COLS; ++col) {
            float x0 = g_mazeOriginX + ((float)col * MAZE_CELL_SIZE);
            float x1 = x0 + MAZE_CELL_SIZE;
            float z0 = g_mazeOriginZ + ((float)row * MAZE_CELL_SIZE);
            float z1 = z0 + MAZE_CELL_SIZE;

            if (!add_quad(
                floorVertices,
                floorIndices,
                &floorVCount,
                &floorICount,
                MAX_FLOOR_VERTICES,
                MAX_FLOOR_INDICES,
                make_vertex(x0, 0.0f, z0, 0.0f, 1.0f),
                make_vertex(x0, 0.0f, z1, 0.0f, 0.0f),
                make_vertex(x1, 0.0f, z1, 1.0f, 0.0f),
                make_vertex(x1, 0.0f, z0, 1.0f, 1.0f)
            )) {
                return E_FAIL;
            }

            if (g_maze[row][col] == '#') {
                float y0 = 0.0f;
                float y1 = MAZE_WALL_HEIGHT;

                if (!add_quad(
                    wallVertices,
                    wallIndices,
                    &wallVCount,
                    &wallICount,
                    MAX_WALL_VERTICES,
                    MAX_WALL_INDICES,
                    make_vertex(x0, y0, z0, 0.0f, 1.0f),
                    make_vertex(x1, y0, z0, 1.0f, 1.0f),
                    make_vertex(x1, y1, z0, 1.0f, 0.0f),
                    make_vertex(x0, y1, z0, 0.0f, 0.0f)
                )) {
                    return E_FAIL;
                }
                if (!add_quad(
                    wallVertices,
                    wallIndices,
                    &wallVCount,
                    &wallICount,
                    MAX_WALL_VERTICES,
                    MAX_WALL_INDICES,
                    make_vertex(x1, y0, z1, 0.0f, 1.0f),
                    make_vertex(x0, y0, z1, 1.0f, 1.0f),
                    make_vertex(x0, y1, z1, 1.0f, 0.0f),
                    make_vertex(x1, y1, z1, 0.0f, 0.0f)
                )) {
                    return E_FAIL;
                }
                if (!add_quad(
                    wallVertices,
                    wallIndices,
                    &wallVCount,
                    &wallICount,
                    MAX_WALL_VERTICES,
                    MAX_WALL_INDICES,
                    make_vertex(x0, y0, z1, 0.0f, 1.0f),
                    make_vertex(x0, y0, z0, 1.0f, 1.0f),
                    make_vertex(x0, y1, z0, 1.0f, 0.0f),
                    make_vertex(x0, y1, z1, 0.0f, 0.0f)
                )) {
                    return E_FAIL;
                }
                if (!add_quad(
                    wallVertices,
                    wallIndices,
                    &wallVCount,
                    &wallICount,
                    MAX_WALL_VERTICES,
                    MAX_WALL_INDICES,
                    make_vertex(x1, y0, z0, 0.0f, 1.0f),
                    make_vertex(x1, y0, z1, 1.0f, 1.0f),
                    make_vertex(x1, y1, z1, 1.0f, 0.0f),
                    make_vertex(x1, y1, z0, 0.0f, 0.0f)
                )) {
                    return E_FAIL;
                }
                if (!add_quad(
                    wallVertices,
                    wallIndices,
                    &wallVCount,
                    &wallICount,
                    MAX_WALL_VERTICES,
                    MAX_WALL_INDICES,
                    make_vertex(x0, y1, z1, 0.0f, 1.0f),
                    make_vertex(x0, y1, z0, 0.0f, 0.0f),
                    make_vertex(x1, y1, z0, 1.0f, 0.0f),
                    make_vertex(x1, y1, z1, 1.0f, 1.0f)
                )) {
                    return E_FAIL;
                }
            }
        }
    }

    hr = create_mesh_buffers(
        floorVertices,
        floorVCount,
        floorIndices,
        floorICount,
        &g_floorVb,
        &g_floorIb
    );
    if (FAILED(hr)) {
        return hr;
    }

    hr = create_mesh_buffers(
        wallVertices,
        wallVCount,
        wallIndices,
        wallICount,
        &g_wallVb,
        &g_wallIb
    );
    if (FAILED(hr)) {
        return hr;
    }

    g_floorVertexCount = floorVCount;
    g_floorPrimitiveCount = floorICount / 3;
    g_wallVertexCount = wallVCount;
    g_wallPrimitiveCount = wallICount / 3;
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_CLIPPING, TRUE);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_LASTPIXEL, FALSE);

    return S_OK;
}

static HRESULT init_d3d(HWND hwnd) {
    D3DPRESENT_PARAMETERS pp;
    HRESULT hr;

    g_d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!g_d3d) {
        return E_FAIL;
    }

    ZeroMemory(&pp, sizeof(pp));
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_UNKNOWN;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

    hr = IDirect3D9_CreateDevice(
        g_d3d,
        D3DADAPTER_DEFAULT,
        D3DDEVTYPE_HAL,
        hwnd,
        D3DCREATE_HARDWARE_VERTEXPROCESSING,
        &pp,
        &g_device
    );
    if (FAILED(hr)) {
        hr = IDirect3D9_CreateDevice(
            g_d3d,
            D3DADAPTER_DEFAULT,
            D3DDEVTYPE_HAL,
            hwnd,
            D3DCREATE_SOFTWARE_VERTEXPROCESSING,
            &pp,
            &g_device
        );
        if (FAILED(hr)) {
            return hr;
        }
    }

    hr = create_maze_buffers();
    if (FAILED(hr)) {
        return hr;
    }

    hr = create_procedural_textures();
    if (FAILED(hr)) {
        return hr;
    }

    hr = create_star_buffer();
    if (FAILED(hr)) {
        return hr;
    }

    IDirect3DDevice9_SetRenderState(g_device, D3DRS_ZENABLE, TRUE);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_LIGHTING, FALSE);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_POINTSPRITEENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_POINTSCALEENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_ALPHABLENDENABLE, FALSE);

    IDirect3DDevice9_SetSamplerState(g_device, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9_SetSamplerState(g_device, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9_SetSamplerState(g_device, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);

    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_prev);
    reset_camera_start();

    return S_OK;
}

static void resize_d3d(UINT width, UINT height) {
    Mat4 proj;
    if (!g_device || height == 0) {
        return;
    }

    proj = mat_perspective_fov_lh((float)(M_PI / 3.0f), (float)width / (float)height, 0.1f, 100.0f);
    IDirect3DDevice9_SetTransform(g_device, D3DTS_PROJECTION, (const D3DMATRIX*)&proj);
    IDirect3DDevice9_SetRenderState(g_device, D3DRS_ZENABLE, TRUE);
}

static void update(void) {
    LARGE_INTEGER now;
    float dt;
    float moveSpeed = 3.2f;
    float dx = 0.0f;
    float dz = 0.0f;
    float yawSin;
    float yawCos;
    float length;
    float newX;
    float newZ;

    QueryPerformanceCounter(&now);
    dt = (float)(now.QuadPart - g_prev.QuadPart) / (float)g_freq.QuadPart;
    g_prev = now;
    if (dt > 0.05f) {
        dt = 0.05f;
    }

    yawSin = sinf(g_camYaw);
    yawCos = cosf(g_camYaw);

    if (g_keys['W']) {
        dx += yawSin;
        dz += yawCos;
    }
    if (g_keys['S']) {
        dx -= yawSin;
        dz -= yawCos;
    }
    if (g_keys['A']) {
        dx -= yawCos;
        dz += yawSin;
    }
    if (g_keys['D']) {
        dx += yawCos;
        dz -= yawSin;
    }

    length = sqrtf((dx * dx) + (dz * dz));
    if (length > 0.0001f) {
        dx /= length;
        dz /= length;

        newX = g_cameraX + (dx * moveSpeed * dt);
        newZ = g_cameraZ + (dz * moveSpeed * dt);

        if (!maze_is_blocked(newX, g_cameraZ)) {
            g_cameraX = newX;
        }
        if (!maze_is_blocked(g_cameraX, newZ)) {
            g_cameraZ = newZ;
        }
    }
}

static void draw_frame(UINT width, UINT height) {
    Mat4 world;
    Mat4 view;
    Mat4 starWorld;
    Mat4 shadowWorld;
    Vec3 eye;
    Vec3 dir;
    Vec3 up;
    float cosPitch;
    float starPointSize = 2.0f;
    union {
        float f;
        DWORD d;
    } starPointSizeBits;
    starPointSizeBits.f = starPointSize;
    if (!g_device || width == 0 || height == 0) {
        return;
    }

    update();

    world = mat_identity();
    cosPitch = cosf(g_camPitch);
    eye.x = g_cameraX;
    eye.y = g_cameraY;
    eye.z = g_cameraZ;
    dir.x = sinf(g_camYaw) * cosPitch;
    dir.y = -sinf(g_camPitch);
    dir.z = cosf(g_camYaw) * cosPitch;
    up.x = 0.0f;
    up.y = 1.0f;
    up.z = 0.0f;
    view = mat_look_to_lh(eye, dir, up);
    starWorld = mat_translation(g_cameraX, g_cameraY, g_cameraZ);
    shadowWorld = mat_shadow_y_plane(g_lightDirX, g_lightDirY, g_lightDirZ, 0.0f, 0.02f);

    IDirect3DDevice9_SetTransform(g_device, D3DTS_WORLD, (const D3DMATRIX*)&world);
    IDirect3DDevice9_SetTransform(g_device, D3DTS_VIEW, (const D3DMATRIX*)&view);

    IDirect3DDevice9_Clear(g_device, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, D3DCOLOR_XRGB(2, 2, 4), 1.0f, 0);

    if (SUCCEEDED(IDirect3DDevice9_BeginScene(g_device))) {
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_ZENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_POINTSIZE, starPointSizeBits.d);
        IDirect3DDevice9_SetTexture(g_device, 0, NULL);
        IDirect3DDevice9_SetTransform(g_device, D3DTS_WORLD, (const D3DMATRIX*)&starWorld);
        IDirect3DDevice9_SetFVF(g_device, FVF_STAR);
        IDirect3DDevice9_SetStreamSource(g_device, 0, g_starVb, 0, sizeof(StarVertex));
        IDirect3DDevice9_DrawPrimitive(g_device, D3DPT_POINTLIST, 0, g_starCount);

        IDirect3DDevice9_SetRenderState(g_device, D3DRS_ZENABLE, TRUE);
        IDirect3DDevice9_SetTransform(g_device, D3DTS_WORLD, (const D3DMATRIX*)&world);
        IDirect3DDevice9_SetFVF(g_device, FVF_VERTEX);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

        IDirect3DDevice9_SetTexture(g_device, 0, (IDirect3DBaseTexture9*)g_floorTexture);
        IDirect3DDevice9_SetStreamSource(g_device, 0, g_floorVb, 0, sizeof(Vertex));
        IDirect3DDevice9_SetIndices(g_device, g_floorIb);
        IDirect3DDevice9_DrawIndexedPrimitive(g_device, D3DPT_TRIANGLELIST, 0, 0, g_floorVertexCount, 0, g_floorPrimitiveCount);

        IDirect3DDevice9_SetTexture(g_device, 0, (IDirect3DBaseTexture9*)g_wallTexture);
        IDirect3DDevice9_SetStreamSource(g_device, 0, g_wallVb, 0, sizeof(Vertex));
        IDirect3DDevice9_SetIndices(g_device, g_wallIb);
        IDirect3DDevice9_DrawIndexedPrimitive(g_device, D3DPT_TRIANGLELIST, 0, 0, g_wallVertexCount, 0, g_wallPrimitiveCount);

        IDirect3DDevice9_SetTransform(g_device, D3DTS_WORLD, (const D3DMATRIX*)&shadowWorld);
        IDirect3DDevice9_SetTexture(g_device, 0, NULL);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_ALPHABLENDENABLE, TRUE);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_ZWRITEENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(110, 0, 0, 0));
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR);
        IDirect3DDevice9_SetStreamSource(g_device, 0, g_wallVb, 0, sizeof(Vertex));
        IDirect3DDevice9_SetIndices(g_device, g_wallIb);
        IDirect3DDevice9_DrawIndexedPrimitive(g_device, D3DPT_TRIANGLELIST, 0, 0, g_wallVertexCount, 0, g_wallPrimitiveCount);

        IDirect3DDevice9_SetRenderState(g_device, D3DRS_ZWRITEENABLE, TRUE);
        IDirect3DDevice9_SetRenderState(g_device, D3DRS_ALPHABLENDENABLE, FALSE);
        IDirect3DDevice9_SetTextureStageState(g_device, 0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

        IDirect3DDevice9_EndScene(g_device);
    }

    IDirect3DDevice9_Present(g_device, NULL, NULL, NULL, NULL);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE: {
            UINT w = LOWORD(lParam);
            UINT h = HIWORD(lParam);
            g_clientWidth = w;
            g_clientHeight = h;
            resize_d3d(w, h);
            return 0;
        }
        case WM_LBUTTONDOWN:
            g_isDragging = TRUE;
            g_lastMouseX = GET_X_LPARAM(lParam);
            g_lastMouseY = GET_Y_LPARAM(lParam);
            SetCapture(hwnd);
            return 0;
        case WM_MOUSEMOVE:
            if (g_isDragging && (wParam & MK_LBUTTON)) {
                int mouseX = GET_X_LPARAM(lParam);
                int mouseY = GET_Y_LPARAM(lParam);
                int dx = mouseX - g_lastMouseX;
                int dy = mouseY - g_lastMouseY;
                const float sensitivity = 0.005f;

                g_camYaw += (float)dx * sensitivity;
                g_camPitch += (float)dy * sensitivity;
                if (g_camPitch > 1.2f) {
                    g_camPitch = 1.2f;
                }
                if (g_camPitch < -1.2f) {
                    g_camPitch = -1.2f;
                }

                g_lastMouseX = mouseX;
                g_lastMouseY = mouseY;
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_isDragging) {
                g_isDragging = FALSE;
                ReleaseCapture();
            }
            return 0;
        case WM_CAPTURECHANGED:
            g_isDragging = FALSE;
            return 0;
        case WM_KILLFOCUS:
            ZeroMemory(g_keys, sizeof(g_keys));
            g_isDragging = FALSE;
            return 0;
        case WM_KEYDOWN:
            if (wParam < 256) {
                g_keys[wParam] = TRUE;
            }
            return 0;
        case WM_KEYUP:
            if (wParam < 256) {
                g_keys[wParam] = FALSE;
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nShowCmd) {
    WNDCLASS wc;
    HWND hwnd;
    MSG msg;
    RECT clientRect;
    RECT rc = {0, 0, 960, 640};

    (void)hPrev;
    (void)lpCmdLine;

    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = "SimpleD3D9Cube";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClass(&wc)) {
        return 1;
    }

    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

    hwnd = CreateWindow(
        wc.lpszClassName,
        "Direct3D9 Maze Walkthrough (C)",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        NULL,
        NULL,
        hInst,
        NULL
    );

    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nShowCmd);
    UpdateWindow(hwnd);

    if (FAILED(init_d3d(hwnd))) {
        MessageBox(hwnd, "Failed to initialize Direct3D 9.", "Error", MB_ICONERROR | MB_OK);
        cleanup_d3d();
        return 1;
    }

    GetClientRect(hwnd, &clientRect);
    g_clientWidth = (UINT)(clientRect.right - clientRect.left);
    g_clientHeight = (UINT)(clientRect.bottom - clientRect.top);
    resize_d3d(g_clientWidth, g_clientHeight);

    while (1) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                cleanup_d3d();
                return (int)msg.wParam;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }

        draw_frame(g_clientWidth, g_clientHeight);
    }
}
