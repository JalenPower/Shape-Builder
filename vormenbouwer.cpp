#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

// raylib includen, werkt op mijn pc en op school
#if __has_include(<raylib.h>) && __has_include(<raymath.h>)
#include <raylib.h>
#include <raymath.h>
#elif __has_include("C:/msys64/ucrt64/include/raylib.h") && __has_include("C:/msys64/ucrt64/include/raymath.h")
#include "C:/msys64/ucrt64/include/raylib.h"
#include "C:/msys64/ucrt64/include/raymath.h"
#elif __has_include("C:/msys64/mingw64/include/raylib.h") && __has_include("C:/msys64/mingw64/include/raymath.h")
#include "C:/msys64/mingw64/include/raylib.h"
#include "C:/msys64/mingw64/include/raymath.h"  
#else
#error raylib niet gevonden!! installeer het eerst
#endif

struct VormSjabloon {
    std::string naam;
    Model model;
};

struct SceneVorm {
    int sjabloonIndex = 0;
    Vector3 positie = {0.0f, 0.0f, 0.0f};
    Vector3 schaal = {1.0f, 1.0f, 1.0f};
    float rotatieY = 0.0f;
    Color kleur = WHITE;

    bool heeftBewerkbaarModel = false;
    Model bewerkbaarModel = {0};
    std::vector<float> basisVertices;
    Vector3 basisMin = {-0.5f, -0.5f, -0.5f};
    Vector3 basisMax = {0.5f, 0.5f, 0.5f};
    std::array<Vector3, 8> hoekOffsets{};
    int actieveHoekIndex = 0;
};

// geeft de originele hoekpositie terug, dus zonder dat je er aan hebt gezeten
static Vector3 PakHoekAnkerPunt(const SceneVorm& vorm, int hoekIndex) {
    return {
        (hoekIndex & 1) ? vorm.basisMax.x : vorm.basisMin.x,
        (hoekIndex & 2) ? vorm.basisMax.y : vorm.basisMin.y,
        (hoekIndex & 4) ? vorm.basisMax.z : vorm.basisMin.z,
    };
}

static Vector3 LokaalNaarWereldPunt(const SceneVorm& vorm, Vector3 lokaalPunt) {
    Vector3 geschaald = Vector3Multiply(lokaalPunt, vorm.schaal);
    Vector3 geroteerd = Vector3RotateByAxisAngle(geschaald, {0.0f, 1.0f, 0.0f}, DEG2RAD * vorm.rotatieY);
    return Vector3Add(vorm.positie, geroteerd);
}

// wereldbeweging -> lokale ruimte van de vorm (nodig voor muis slepen)
static Vector3 WereldDeltaNaarLokaleDelta(const SceneVorm& vorm, Vector3 wereldDelta) {
    Vector3 zonderRotatie = Vector3RotateByAxisAngle(wereldDelta, {0.0f, 1.0f, 0.0f}, DEG2RAD * -vorm.rotatieY);
    Vector3 lokaal = zonderRotatie;
    if (std::fabs(vorm.schaal.x) > 0.0001f) lokaal.x /= vorm.schaal.x;
    if (std::fabs(vorm.schaal.y) > 0.0001f) lokaal.y /= vorm.schaal.y;
    if (std::fabs(vorm.schaal.z) > 0.0001f) lokaal.z /= vorm.schaal.z;
    return lokaal;
}

static bool SnijRayMetHorizontaalVlak(const Ray& ray, float vlakY, Vector3* raakPunt) {
    if (std::fabs(ray.direction.y) < 0.0001f) return false;

    float t = (vlakY - ray.position.y) / ray.direction.y;
    if (t < 0.0f) return false;

    raakPunt->x = ray.position.x + ray.direction.x * t;
    raakPunt->y = vlakY;
    raakPunt->z = ray.position.z + ray.direction.z * t;
    return true;
}

// bouwt mesh van losse driehoeken, elke 3 punten = 1 driehoek
static Mesh MaakMeshUitDriehoeken(const std::vector<Vector3>& verts, const char* naam) {
    Mesh mesh = {0};

    if (verts.empty() || (verts.size() % 3) != 0) {
        TraceLog(LOG_WARNING, "[%s] verkeerde vertex count", naam);
        return mesh;
    }

    mesh.vertexCount  = (int)verts.size();
    mesh.triangleCount = mesh.vertexCount / 3;
    mesh.vertices = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    mesh.normals  = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));

    if (!mesh.vertices || !mesh.normals) {
        if (mesh.vertices) MemFree(mesh.vertices);
        if (mesh.normals)  MemFree(mesh.normals);
        return (Mesh){0};
    }

    for (int i = 0; i < mesh.vertexCount; i++) {
        mesh.vertices[i*3+0] = verts[i].x;
        mesh.vertices[i*3+1] = verts[i].y;
        mesh.vertices[i*3+2] = verts[i].z;
    }

    for (int t = 0; t < mesh.triangleCount; t++) {
        Vector3 p0 = verts[t*3+0];
        Vector3 p1 = verts[t*3+1];
        Vector3 p2 = verts[t*3+2];
        Vector3 n  = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p1, p0), Vector3Subtract(p2, p0)));
        for (int v = 0; v < 3; v++) {
            int idx = t*3+v;
            mesh.normals[idx*3+0] = n.x;
            mesh.normals[idx*3+1] = n.y;
            mesh.normals[idx*3+2] = n.z;
        }
    }

    UploadMesh(&mesh, false);
    return mesh;
}

static Mesh MaakPiramideMesh(float breedte, float diepte, float hoogte) {
    float hb = breedte * 0.5f;
    float hd = diepte  * 0.5f;

    Vector3 top = {0.0f, hoogte, 0.0f};
    Vector3 b0  = {-hb, 0.0f, -hd};
    Vector3 b1  = { hb, 0.0f, -hd};
    Vector3 b2  = { hb, 0.0f,  hd};
    Vector3 b3  = {-hb, 0.0f,  hd};

    return MaakMeshUitDriehoeken({
        top,b0,b1,  top,b1,b2,  top,b2,b3,  top,b3,b0,
        b0,b3,b2,   b0,b2,b1,
    }, "Piramide");
}

// Prisma Mesh
static Mesh MaakDriehoekPrismaMesh(float breedte, float diepte, float hoogte) {
    float hb = breedte * 0.5f;
    float hd = diepte  * 0.5f;

    Vector3 v0 = {-hb, 0.0f,    -hd};
    Vector3 v1 = { hb, 0.0f,    -hd};
    Vector3 v2 = {0.0f, hoogte, -hd};
    Vector3 v3 = {-hb, 0.0f,     hd};
    Vector3 v4 = { hb, 0.0f,     hd};
    Vector3 v5 = {0.0f, hoogte,  hd};

    return MaakMeshUitDriehoeken({
        v0,v1,v2,  v3,v5,v4,      // voor en achter
        v0,v3,v4,  v0,v4,v1,      // bodem
        v0,v2,v5,  v0,v5,v3,      // linkerzijde
        v1,v4,v5,  v1,v5,v2,      // rechterzijde
    }, "DriehoekPrisma");
}

static Mesh MaakDriehoekPlaatMesh(float zijde) {
    float h  = std::sqrt(3.0f) * 0.5f * zijde;
    Vector3 p0 = {-zijde*0.5f, 0.0f, -h/3.0f};
    Vector3 p1 = { zijde*0.5f, 0.0f, -h/3.0f};
    Vector3 p2 = {0.0f,        0.0f,  2.0f*h/3.0f};

    // voor+achterkant anders is de ene kant zwart
    return MaakMeshUitDriehoeken({p0,p1,p2, p0,p2,p1}, "DriehoekPlaat");
}

static SceneVorm MaakSceneVorm(int sjabloonIndex, Vector3 positie, Color kleur) {
    SceneVorm v;
    v.sjabloonIndex = sjabloonIndex;
    v.positie       = positie;
    v.kleur         = kleur;
    return v;
}

static void GeefBewerkbaarModelVrij(SceneVorm& vorm) {
    if (vorm.heeftBewerkbaarModel) {
        UnloadModel(vorm.bewerkbaarModel);
        vorm.bewerkbaarModel      = {0};
        vorm.heeftBewerkbaarModel = false;
    }
    vorm.basisVertices.clear();
}

static void HerberekenGladdeNormalen(Mesh& mesh) {
    if (!mesh.normals) return;

    for (int i = 0; i < mesh.vertexCount * 3; i++) mesh.normals[i] = 0.0f;

    auto telOp = [&](int i0, int i1, int i2) {
        Vector3 p0 = {mesh.vertices[i0*3], mesh.vertices[i0*3+1], mesh.vertices[i0*3+2]};
        Vector3 p1 = {mesh.vertices[i1*3], mesh.vertices[i1*3+1], mesh.vertices[i1*3+2]};
        Vector3 p2 = {mesh.vertices[i2*3], mesh.vertices[i2*3+1], mesh.vertices[i2*3+2]};
        Vector3 n  = Vector3CrossProduct(Vector3Subtract(p1,p0), Vector3Subtract(p2,p0));
        for (int idx : {i0,i1,i2}) {
            mesh.normals[idx*3+0] += n.x;
            mesh.normals[idx*3+1] += n.y;
            mesh.normals[idx*3+2] += n.z;
        }
    };

    if (mesh.indices)
        for (int t = 0; t < mesh.triangleCount; t++)
            telOp(mesh.indices[t*3], mesh.indices[t*3+1], mesh.indices[t*3+2]);
    else
        for (int t = 0; t < mesh.triangleCount; t++)
            telOp(t*3, t*3+1, t*3+2);

    for (int i = 0; i < mesh.vertexCount; i++) {
        Vector3 n = {mesh.normals[i*3], mesh.normals[i*3+1], mesh.normals[i*3+2]};
        n = Vector3Normalize(n);
        mesh.normals[i*3+0] = n.x;
        mesh.normals[i*3+1] = n.y;
        mesh.normals[i*3+2] = n.z;
    }
}

// maakt een kopie van de mesh zodat we die apart kunnen vervormen
// (niet het sjabloon zelf aanpassen want dan gaat het mis bij meerdere vormen)
static void BouwBewerkbaarVormModel(SceneVorm& vorm, const VormSjabloon& sjabloon) {
    GeefBewerkbaarModelVrij(vorm);

    if (sjabloon.model.meshCount <= 0 || !sjabloon.model.meshes) {
        TraceLog(LOG_WARNING, "[%s] geen mesh beschikbaar", sjabloon.naam.c_str());
        return;
    }

    const Mesh& bron = sjabloon.model.meshes[0];
    if (bron.vertexCount <= 0 || !bron.vertices) return;

    Mesh kopie = {0};
    kopie.vertexCount   = bron.vertexCount;
    kopie.triangleCount = bron.triangleCount;
    kopie.vertices = (float*)MemAlloc(kopie.vertexCount * 3 * sizeof(float));
    kopie.normals  = (float*)MemAlloc(kopie.vertexCount * 3 * sizeof(float));

    if (!kopie.vertices || !kopie.normals) {
        if (kopie.vertices) MemFree(kopie.vertices);
        if (kopie.normals)  MemFree(kopie.normals);
        return;
    }

    std::memcpy(kopie.vertices, bron.vertices, kopie.vertexCount * 3 * sizeof(float));
    if (bron.normals)
        std::memcpy(kopie.normals, bron.normals, kopie.vertexCount * 3 * sizeof(float));
    else
        for (int i = 0; i < kopie.vertexCount * 3; i++) kopie.normals[i] = 0.0f;

    if (bron.texcoords) {
        kopie.texcoords = (float*)MemAlloc(kopie.vertexCount * 2 * sizeof(float));
        if (kopie.texcoords)
            std::memcpy(kopie.texcoords, bron.texcoords, kopie.vertexCount * 2 * sizeof(float));
    }
    if (bron.indices) {
        kopie.indices = (unsigned short*)MemAlloc(kopie.triangleCount * 3 * sizeof(unsigned short));
        if (kopie.indices)
            std::memcpy(kopie.indices, bron.indices, kopie.triangleCount * 3 * sizeof(unsigned short));
    }

    UploadMesh(&kopie, false);
    vorm.bewerkbaarModel      = LoadModelFromMesh(kopie);
    vorm.heeftBewerkbaarModel = true;
    vorm.basisVertices.assign(kopie.vertices, kopie.vertices + kopie.vertexCount * 3);

    vorm.basisMin = {vorm.basisVertices[0], vorm.basisVertices[1], vorm.basisVertices[2]};
    vorm.basisMax = vorm.basisMin;
    for (int i = 0; i < kopie.vertexCount; i++) {
        Vector3 p = {vorm.basisVertices[i*3], vorm.basisVertices[i*3+1], vorm.basisVertices[i*3+2]};
        vorm.basisMin = Vector3Min(vorm.basisMin, p);
        vorm.basisMax = Vector3Max(vorm.basisMax, p);
    }

    for (Vector3& o : vorm.hoekOffsets) o = {0,0,0};
    vorm.actieveHoekIndex = 0;
}

// voorkomt NaN crashes als er iets misgaat met de data
static void HerstelOngeldigeVormData(SceneVorm& vorm) {
    auto ok = [](float w){ return std::isfinite(w); };

    if (!ok(vorm.positie.x) || !ok(vorm.positie.y) || !ok(vorm.positie.z))
        vorm.positie = {0.0f, 0.5f, 0.0f};
    if (!ok(vorm.schaal.x)  || vorm.schaal.x <= 0.0f) vorm.schaal.x = 1.0f;
    if (!ok(vorm.schaal.y)  || vorm.schaal.y <= 0.0f) vorm.schaal.y = 1.0f;
    if (!ok(vorm.schaal.z)  || vorm.schaal.z <= 0.0f) vorm.schaal.z = 1.0f;
    if (!ok(vorm.rotatieY)) vorm.rotatieY = 0.0f;
}

// trilineaire interpolatie: elke vertex wordt beinvloed door alle 8 hoeken
// hoe dichter bij een hoek, hoe meer die hoek invloed heeft
static void PasHoekVervormingToe(SceneVorm& vorm) {
    if (!vorm.heeftBewerkbaarModel || vorm.basisVertices.empty()) return;

    Mesh& mesh = vorm.bewerkbaarModel.meshes[0];
    float dx = vorm.basisMax.x - vorm.basisMin.x; if (dx < 0.0001f) dx = 1.0f;
    float dy = vorm.basisMax.y - vorm.basisMin.y; if (dy < 0.0001f) dy = 1.0f;
    float dz = vorm.basisMax.z - vorm.basisMin.z; if (dz < 0.0001f) dz = 1.0f;

    for (int i = 0; i < mesh.vertexCount; i++) {
        Vector3 basis = {vorm.basisVertices[i*3], vorm.basisVertices[i*3+1], vorm.basisVertices[i*3+2]};

        float tx = Clamp((basis.x - vorm.basisMin.x) / dx, 0.0f, 1.0f);
        float ty = Clamp((basis.y - vorm.basisMin.y) / dy, 0.0f, 1.0f);
        float tz = Clamp((basis.z - vorm.basisMin.z) / dz, 0.0f, 1.0f);

        Vector3 delta = {0,0,0};
        for (int h = 0; h < 8; h++) {
            float w = ((h&1)?tx:(1-tx)) * ((h&2)?ty:(1-ty)) * ((h&4)?tz:(1-tz));
            delta = Vector3Add(delta, Vector3Scale(vorm.hoekOffsets[h], w));
        }

        Vector3 nieuw = Vector3Add(basis, delta);
        mesh.vertices[i*3+0] = nieuw.x;
        mesh.vertices[i*3+1] = nieuw.y;
        mesh.vertices[i*3+2] = nieuw.z;
    }

    HerberekenGladdeNormalen(mesh);
    UpdateMeshBuffer(mesh, 0, mesh.vertices, mesh.vertexCount * 3 * sizeof(float), 0);
    UpdateMeshBuffer(mesh, 2, mesh.normals,  mesh.vertexCount * 3 * sizeof(float), 0);
}

static float PakLaagsteWereldY(const SceneVorm& vorm) {
    if (!vorm.heeftBewerkbaarModel)
        return vorm.positie.y - vorm.schaal.y * 0.5f;

    const Mesh& mesh = vorm.bewerkbaarModel.meshes[0];
    float minY = 1e30f;
    for (int i = 0; i < mesh.vertexCount; i++) {
        Vector3 lok = {mesh.vertices[i*3], mesh.vertices[i*3+1], mesh.vertices[i*3+2]};
        float wy = LokaalNaarWereldPunt(vorm, lok).y;
        if (wy < minY) minY = wy;
    }
    return minY;
}

static void HoudVormOpGrond(SceneVorm& vorm) {
    vorm.positie.y -= PakLaagsteWereldY(vorm);
}

static void VoegVormToeAanScene(
    std::vector<SceneVorm>& vormen,
    const std::vector<VormSjabloon>& sjablonen,
    int& selectie,
    int sjabloonIdx, Vector3 pos, Color kleur)
{
    vormen.push_back(MaakSceneVorm(sjabloonIdx, pos, kleur));
    selectie = (int)vormen.size() - 1;
    BouwBewerkbaarVormModel(vormen[selectie], sjablonen[sjabloonIdx]);
}

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Project Jalen - 3D Vormenbouwer");
    SetTargetFPS(60);

    Camera3D camera = {0};
    camera.position   = {8.0f, 7.0f, 8.0f};
    camera.target     = {0.0f, 0.8f, 0.0f};
    camera.up         = {0.0f, 1.0f, 0.0f};
    camera.fovy       = 60.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    std::vector<VormSjabloon> sjablonen;
    sjablonen.push_back({"Kubus",          LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f))});
    sjablonen.push_back({"Bol",            LoadModelFromMesh(GenMeshSphere(0.6f, 24, 24))});
    sjablonen.push_back({"Cilinder",       LoadModelFromMesh(GenMeshCylinder(0.5f, 1.2f, 24))});
    sjablonen.push_back({"Piramide",       LoadModelFromMesh(MaakPiramideMesh(1.2f, 1.2f, 1.4f))});
    sjablonen.push_back({"DriehoekPrisma", LoadModelFromMesh(MaakDriehoekPrismaMesh(1.2f, 1.2f, 1.2f))});
    sjablonen.push_back({"VierkantPlaat",  LoadModelFromMesh(GenMeshPlane(1.4f, 1.4f, 1, 1))});
    sjablonen.push_back({"DriehoekPlaat",  LoadModelFromMesh(MaakDriehoekPlaatMesh(1.4f))});
    sjablonen.push_back({"Lijn",           LoadModelFromMesh(GenMeshCube(1.8f, 0.08f, 0.08f))});

    std::vector<SceneVorm> vormen;
    int selectie = -1;

    bool hoekModus      = false;
    bool hoekSleept     = false;
    bool grondAnker     = false;

    Vector3 sleepStartWereld = {0,0,0};
    Vector3 sleepStartOffset = {0,0,0};
    float   sleepVlakY       = 0.0f;
    float   sleepStartMuisY  = 0.0f;

    while (!WindowShouldClose()) {
        UpdateCamera(&camera, CAMERA_FREE);

        float dt        = GetFrameTime();
        float beweegSnl = IsKeyDown(KEY_LEFT_SHIFT) ? 4.5f : 2.0f;
        float hoekStap  = (IsKeyDown(KEY_LEFT_SHIFT) ? 1.2f : 0.6f) * dt;

        if (IsKeyPressed(KEY_B)) hoekModus  = !hoekModus;
        if (IsKeyPressed(KEY_H)) grondAnker = !grondAnker;
        if (!hoekModus) hoekSleept = false;

        if (IsKeyPressed(KEY_ONE)   || IsKeyPressed(KEY_KP_1)) VoegVormToeAanScene(vormen, sjablonen, selectie, 0, {0,0.5f,0}, RED);
        if (IsKeyPressed(KEY_TWO)   || IsKeyPressed(KEY_KP_2)) VoegVormToeAanScene(vormen, sjablonen, selectie, 1, {0,0.6f,0}, ORANGE);
        if (IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_KP_3)) VoegVormToeAanScene(vormen, sjablonen, selectie, 2, {0,0.6f,0}, GOLD);
        if (IsKeyPressed(KEY_FOUR)  || IsKeyPressed(KEY_KP_4)) VoegVormToeAanScene(vormen, sjablonen, selectie, 3, {0,0,0},    SKYBLUE);
        if (IsKeyPressed(KEY_FIVE)  || IsKeyPressed(KEY_KP_5)) VoegVormToeAanScene(vormen, sjablonen, selectie, 4, {0,0,0},    GREEN);
        if (IsKeyPressed(KEY_SIX)   || IsKeyPressed(KEY_KP_6)) VoegVormToeAanScene(vormen, sjablonen, selectie, 5, {0,0.01f,0},BLUE);
        if (IsKeyPressed(KEY_SEVEN) || IsKeyPressed(KEY_KP_7)) VoegVormToeAanScene(vormen, sjablonen, selectie, 6, {0,0.01f,0},PURPLE);
        if (IsKeyPressed(KEY_EIGHT) || IsKeyPressed(KEY_KP_8)) VoegVormToeAanScene(vormen, sjablonen, selectie, 7, {0,0.2f,0}, MAROON);

        if (IsKeyPressed(KEY_TAB) && !vormen.empty())
            selectie = (selectie + 1) % (int)vormen.size();

        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            bool geklikt = false;

            if (hoekModus && selectie >= 0 && selectie < (int)vormen.size()) {
                SceneVorm& vorm = vormen[selectie];
                float dichtstbij = 1e30f;
                int gekozen = -1;

                for (int h = 0; h < 8; h++) {
                    Vector3 lok = Vector3Add(PakHoekAnkerPunt(vorm, h), vorm.hoekOffsets[h]);
                    Vector3 wrl = LokaalNaarWereldPunt(vorm, lok);
                    float px = Vector2Distance(GetWorldToScreen(wrl, camera), GetMousePosition());
                    if (px < dichtstbij) { dichtstbij = px; gekozen = h; }
                }

                if (gekozen >= 0 && dichtstbij < 26.0f) {
                    vorm.actieveHoekIndex = gekozen;
                    hoekSleept = true;

                    Vector3 lok = Vector3Add(PakHoekAnkerPunt(vorm, gekozen), vorm.hoekOffsets[gekozen]);
                    Vector3 wrl = LokaalNaarWereldPunt(vorm, lok);
                    sleepVlakY      = wrl.y;
                    sleepStartOffset = vorm.hoekOffsets[gekozen];
                    sleepStartMuisY = GetMousePosition().y;

                    Ray ray = GetMouseRay(GetMousePosition(), camera);
                    if (!SnijRayMetHorizontaalVlak(ray, sleepVlakY, &sleepStartWereld))
                        sleepStartWereld = wrl;

                    geklikt = true;
                }
            }

            if (!geklikt) {
                Ray ray = GetMouseRay(GetMousePosition(), camera);
                float dichtstbij = 1e30f;
                int gekozen = -1;

                for (int i = 0; i < (int)vormen.size(); i++) {
                    const SceneVorm& v = vormen[i];
                    Vector3 half = Vector3Scale(v.schaal, 0.8f);
                    BoundingBox box = {
                        {v.positie.x-half.x, v.positie.y-half.y, v.positie.z-half.z},
                        {v.positie.x+half.x, v.positie.y+half.y, v.positie.z+half.z},
                    };
                    RayCollision hit = GetRayCollisionBox(ray, box);
                    if (hit.hit && hit.distance < dichtstbij) {
                        dichtstbij = hit.distance;
                        gekozen = i;
                    }
                }
                if (gekozen >= 0) selectie = gekozen;
            }
        }

        if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) hoekSleept = false;

        if (selectie >= 0 && selectie < (int)vormen.size()) {
            SceneVorm& vorm = vormen[selectie];

            if (!hoekModus) {
                if (IsKeyPressed(KEY_J)) {
                    vorm.sjabloonIndex = (vorm.sjabloonIndex - 1 + (int)sjablonen.size()) % (int)sjablonen.size();
                    BouwBewerkbaarVormModel(vorm, sjablonen[vorm.sjabloonIndex]);
                }
                if (IsKeyPressed(KEY_K)) {
                    vorm.sjabloonIndex = (vorm.sjabloonIndex + 1) % (int)sjablonen.size();
                    BouwBewerkbaarVormModel(vorm, sjablonen[vorm.sjabloonIndex]);
                }
            }

            if (hoekModus) {
                if (IsKeyPressed(KEY_LEFT_BRACKET))  vorm.actieveHoekIndex = (vorm.actieveHoekIndex + 7) % 8;
                if (IsKeyPressed(KEY_RIGHT_BRACKET)) vorm.actieveHoekIndex = (vorm.actieveHoekIndex + 1) % 8;

                float wiel = GetMouseWheelMove();
                if (wiel > 0) vorm.actieveHoekIndex = (vorm.actieveHoekIndex + 1) % 8;
                if (wiel < 0) vorm.actieveHoekIndex = (vorm.actieveHoekIndex + 7) % 8;

                Vector3& off = vorm.hoekOffsets[vorm.actieveHoekIndex];
                bool gewijzigd = false;

                if (IsKeyDown(KEY_J)) { off.x -= hoekStap; gewijzigd = true; }
                if (IsKeyDown(KEY_L)) { off.x += hoekStap; gewijzigd = true; }
                if (IsKeyDown(KEY_I)) { off.y += hoekStap; gewijzigd = true; }
                if (IsKeyDown(KEY_K)) { off.y -= hoekStap; gewijzigd = true; }
                if (IsKeyDown(KEY_U)) { off.z -= hoekStap; gewijzigd = true; }
                if (IsKeyDown(KEY_O)) { off.z += hoekStap; gewijzigd = true; }

                if (IsKeyPressed(KEY_ZERO) || IsKeyPressed(KEY_KP_0)) { off = {0,0,0}; gewijzigd = true; }
                if (IsKeyPressed(KEY_P)) {
                    for (Vector3& o : vorm.hoekOffsets) o = {0,0,0};
                    gewijzigd = true;
                }

                if (hoekSleept) {
                    Ray ray = GetMouseRay(GetMousePosition(), camera);
                    Vector3 raak = sleepStartWereld;
                    if (SnijRayMetHorizontaalVlak(ray, sleepVlakY, &raak)) {
                        Vector3 lok = WereldDeltaNaarLokaleDelta(vorm, Vector3Subtract(raak, sleepStartWereld));
                        off.x = sleepStartOffset.x + lok.x;
                        off.z = sleepStartOffset.z + lok.z;
                        gewijzigd = true;
                    }
                    if (IsKeyDown(KEY_LEFT_SHIFT)) {
                        off.y = sleepStartOffset.y + (sleepStartMuisY - GetMousePosition().y) * 0.005f;
                        gewijzigd = true;
                    }
                }

                if (gewijzigd) {
                    off.x = Clamp(off.x, -1.5f, 1.5f);
                    off.y = Clamp(off.y, -1.5f, 1.5f);
                    off.z = Clamp(off.z, -1.5f, 1.5f);
                    PasHoekVervormingToe(vorm);
                }
            }

            if (!grondAnker) {
                if (IsKeyDown(KEY_A)) vorm.positie.x -= beweegSnl * dt;
                if (IsKeyDown(KEY_D)) vorm.positie.x += beweegSnl * dt;
                if (IsKeyDown(KEY_W)) vorm.positie.z -= beweegSnl * dt;
                if (IsKeyDown(KEY_S)) vorm.positie.z += beweegSnl * dt;
                if (IsKeyDown(KEY_Q)) vorm.positie.y += beweegSnl * dt;
                if (IsKeyDown(KEY_E)) vorm.positie.y -= beweegSnl * dt;
            }

            if (IsKeyDown(KEY_Z)) vorm.rotatieY -= 90.0f * dt;
            if (IsKeyDown(KEY_X)) vorm.rotatieY += 90.0f * dt;
            if (IsKeyDown(KEY_C)) vorm.schaal = Vector3Scale(vorm.schaal, 1.0f + 1.2f * dt);
            if (IsKeyDown(KEY_V)) vorm.schaal = Vector3Scale(vorm.schaal, fmaxf(0.05f, 1.0f - 1.2f * dt));

            vorm.schaal.x = Clamp(vorm.schaal.x, 0.1f, 5.0f);
            vorm.schaal.y = Clamp(vorm.schaal.y, 0.1f, 5.0f);
            vorm.schaal.z = Clamp(vorm.schaal.z, 0.1f, 5.0f);

            HerstelOngeldigeVormData(vorm);

            if (IsKeyPressed(KEY_F)) {
                vorm.kleur = {
                    (unsigned char)GetRandomValue(40, 255),
                    (unsigned char)GetRandomValue(40, 255),
                    (unsigned char)GetRandomValue(40, 255),
                    255
                };
            }

            if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) {
                GeefBewerkbaarModelVrij(vorm);
                vormen.erase(vormen.begin() + selectie);
                selectie = vormen.empty() ? -1 : selectie % (int)vormen.size();
            }

            if (grondAnker && selectie >= 0 && selectie < (int)vormen.size())
                HoudVormOpGrond(vorm);
        }

        BeginDrawing();
        ClearBackground({18, 20, 25, 255});

        BeginMode3D(camera);
        DrawGrid(25, 1.0f);

        for (int i = 0; i < (int)vormen.size(); i++) {
            const SceneVorm& vorm = vormen[i];
            const Model& mdl = vorm.heeftBewerkbaarModel ? vorm.bewerkbaarModel : sjablonen[vorm.sjabloonIndex].model;

            DrawModelEx(mdl, vorm.positie, {0,1,0}, vorm.rotatieY, vorm.schaal, vorm.kleur);

            if (i == selectie) {
                DrawCubeWiresV(vorm.positie, Vector3Scale(vorm.schaal, 1.35f), YELLOW);

                if (hoekModus) {
                    for (int h = 0; h < 8; h++) {
                        Vector3 lok = Vector3Add(PakHoekAnkerPunt(vorm, h), vorm.hoekOffsets[h]);
                        Vector3 wrl = LokaalNaarWereldPunt(vorm, lok);
                        bool actief = (h == vorm.actieveHoekIndex);
                        DrawSphereWires(wrl, actief ? 0.09f : 0.06f, 8, 8, actief ? ORANGE : SKYBLUE);
                    }
                }
            }
        }
        EndMode3D();

        DrawRectangle(12, 12, 980, 250, Fade(BLACK, 0.65f));
        DrawText("3D Vormenbouwer", 24, 20, 26, RAYWHITE);
        DrawText("Toevoegen: 1 Kubus  2 Bol  3 Cilinder  4 Piramide  5 DriehoekPrisma  6 VierkantPlaat  7 DriehoekPlaat  8 Lijn", 24, 56, 16, LIGHTGRAY);
        DrawText("Selectie: TAB/klik | Verwijderen: DEL | Kleur: F | Type wisselen: J/K", 24, 82, 16, LIGHTGRAY);
        DrawText("Bewegen: W A S D Q/E | Roteren: Z/X | Schalen: C/V", 24, 108, 16, LIGHTGRAY);
        DrawText("Hoekbewerking: B | Grondanker: H", 24, 134, 16, LIGHTGRAY);
        DrawText("Hoeken: klik+sleep (SHIFT = Y) | [ ] = hoek wisselen | 0 = reset hoek | P = reset alles", 24, 160, 16, LIGHTGRAY);

        std::string selectieLabel = "Geselecteerd: geen";
        if (selectie >= 0 && selectie < (int)vormen.size()) {
            const SceneVorm& vorm = vormen[selectie];
            selectieLabel = "Geselecteerd: #" + std::to_string(selectie) + " (" + sjablonen[vorm.sjabloonIndex].naam + ")";
            DrawText(TextFormat("Hoekmodus: %s | Actieve hoek: %d", hoekModus ? "AAN" : "UIT", vorm.actieveHoekIndex + 1), 24, 186, 16, YELLOW);
            Vector3 o = vorm.hoekOffsets[vorm.actieveHoekIndex];
            DrawText(TextFormat("Hoek offset: X %.2f  Y %.2f  Z %.2f", o.x, o.y, o.z), 24, 210, 16, RAYWHITE);
        } else {
            DrawText(TextFormat("Hoekmodus: %s", hoekModus ? "AAN" : "UIT"), 24, 186, 16, YELLOW);
        }

        DrawText(selectieLabel.c_str(), 24, 234, 16, YELLOW);
        DrawText(TextFormat("Totaal: %d", (int)vormen.size()), 360, 234, 16, RAYWHITE);
        DrawText(TextFormat("Grondanker: %s", grondAnker ? "AAN" : "UIT"), 560, 234, 16, grondAnker ? GREEN : LIGHTGRAY);

        EndDrawing();
    }

    for (SceneVorm& v : vormen) GeefBewerkbaarModelVrij(v);
    for (VormSjabloon& s : sjablonen) UnloadModel(s.model);
    CloseWindow();
    return 0;
}
