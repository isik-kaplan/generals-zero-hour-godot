// SPDX-License-Identifier: GPL-3.0-or-later
// Plain interface between the engine and the program that shows it. No engine or Godot types cross it.
// Positions use Godot's axes: x right, y up, z towards the viewer. Transforms are 3 rows of 4 (rotation, then translation).
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Every part has one matrix in ZheScene::matrices, or one per bone. before is where the same part was in the previous
// scene (in that scene's list), or -1. Drawing between the two makes 30 steps per second look smooth.
// tint is added to the light on it: red, green, blue as (value + 2) * 63.75 in 8 bits each. No tint is ZHE_NO_TINT.
enum : uint32_t { ZHE_NO_TINT = 0x808080 };
// How a part is drawn: as it is; the same for buildings, which cover units; the shape of a unit where a building covers it, in color;
// the glow of a spotted stealth unit, as strong as opacity.
enum ZheKind { ZHE_KIND_PLAIN, ZHE_KIND_BUILDING, ZHE_KIND_COVERED, ZHE_KIND_GLOW };
struct ZheInstance { int32_t mesh; int32_t now, before; uint32_t color; float opacity; uint32_t tint = ZHE_NO_TINT; uint32_t slide = 0; /* of the texture: u and v in 1/4096, 12 bits each */ bool infantry = false; /* the lamps shine brighter on these */ int kind = ZHE_KIND_PLAIN; };
struct ZheScene { std::vector<ZheInstance> instances; std::vector<float> matrices; };

enum ZheBlend { ZHE_OPAQUE, ZHE_CUTOUT, ZHE_ALPHA, ZHE_ADD, ZHE_MULTIPLY, ZHE_SCREEN, ZHE_DECAL_ALPHA, ZHE_DECAL_ADD, ZHE_TRACK, ZHE_HAZE, ZHE_SORTED }; // screen: black is see-through; haze: bends what is behind it, only its opacity counts
// Particles that share a texture. 16 floats each: position, size, previous position, previous size, angle, layer, 1 if it adds, 1 unused, colour.
// Those with ZHE_SORTED come in one list, the farthest first, because smoke and fire of different textures lie between each other. Each names
// its texture by a layer, below ZHE_LAYERS; layers holds the names of those in use. A layer keeps its texture until the program ends.
enum { ZHE_LAYERS = 96 };
struct ZheSprites { std::string texture; int blend; bool flat; std::vector<float> data; std::map<int, std::string> layers; };
// Triangles. sides: for lines that turn towards the viewer, the direction and the signed half width of each point.
struct ZheGeometry { std::string texture; int blend = ZHE_ALPHA; std::vector<float> positions, uvs, colors, sides, normals; /* empty: up */ std::vector<int32_t> indices; };
struct ZheEffects { std::vector<ZheSprites> sprites; std::vector<ZheGeometry> lines; };
void zheEffects(ZheEffects &out); // call after zheScene
// Flashes of explosions and other short lights, 8 numbers each: place, inner radius, colour, outer radius. Call once per step.
void zheFlashes(std::vector<float> &out);
enum ZheGround { ZHE_ROADS, ZHE_SCORCHES, ZHE_BRIDGES };
uint32_t zheGroundVersion(int kind); // changes when the geometry has to be fetched again
void zheGround(int kind, std::vector<ZheGeometry> &out);
uint32_t zheTerrainVersion();

// How the team colour is applied: over the whole surface, to a palette, or where the texture is transparent.
enum ZheHouse { ZHE_HOUSE_NONE, ZHE_HOUSE_TINT, ZHE_HOUSE_PALETTE, ZHE_HOUSE_ALPHA };
// Where the coordinates of a texture come from: the mesh, or the direction of the surface or of its reflection, seen from the camera or in the world.
enum ZheMapping { ZHE_MAP_MESH, ZHE_MAP_NORMAL, ZHE_MAP_REFLECTION, ZHE_MAP_WORLD_NORMAL, ZHE_MAP_WORLD_REFLECTION };
struct ZheStage { char texture[128]; int mapping, uvs; /* number of the set in the mesh */ bool slides; /* moves by the slide of the instance */ float scale[2]; };
// One layer of a surface, with the numbers of the original's ShaderClass. The second stage is used when detailColor or detailAlpha is not 0.
struct ZhePass
{
	ZheStage stages[2];
	int src, dst, gradient, detailColor, detailAlpha; bool alphaTest;
	bool lit, ambientFromMesh, diffuseFromMesh; // from the colours of the points instead of these:
	float ambient[3], diffuse[3], emissive[3], opacity;
};
// texture, mask and blend describe the main layer alone. mask: a second texture that has the transparency, or empty.
struct ZheSurface { char texture[128]; char mask[128]; int blend; bool twoSided; int house; std::vector<ZhePass> passes; std::vector<int32_t> indices; };
struct ZheMesh { char name[64]; bool skinned; std::vector<float> positions, normals, uvs, moreUvs; /* sets 1 and 2, 4 numbers for each point, or empty */ std::vector<uint8_t> colors; /* rgba or empty */ std::vector<uint16_t> bones; std::vector<ZheSurface> surfaces; };

struct ZheTerrain { int width, height, border; float cellSize; std::vector<float> heights; };
struct ZheWater { float level; std::vector<float> points; }; // x,z pairs

struct ZheMatch
{
	std::string gameDir, baseDir, userDir, map;
	int humans = 0, computers = 2, localSlot = 0, seed = 1; // no humans: watch the computer players
	std::string relayHost, relayPort;                       // empty: play on this machine only
	uint64_t token = 0;
	int simulatedLoss = 0;                                  // percent, for testing
};
bool zheStart(const ZheMatch &match, char *error, size_t errorSize);
// For tests: a battle between computer players as fast as possible, with checksums printed. args as for the old program (-aiMatch ...). 0 = finished.
int zheBattle(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::vector<std::string> &args);
// Call 30 times per second. Runs the turns that are due (usually 1) up to lastTurn and returns how many, or -1 when the match is over.
int zheTick(uint32_t lastTurn = 0xFFFFFFFFu);
uint32_t zheTurn();
uint32_t zheFrame();
void zheOrderCounts(uint32_t &received, uint32_t &refused); // orders of all players that reached this machine
uint32_t zheWaited();            // ticks spent waiting for the relay
uint32_t zheLastChecksumTurn();  // checksums are taken every 30 turns and compared by the relay
uint32_t zheLastChecksum();

// slot is the player's place in the match, or -1 for neutral things.
struct ZheObject { uint32_t id; int slot; bool own, canMove, canProduce, canBuild, building; float x, y, z, radius, health, maxHealth; };
void zheObjects(std::vector<ZheObject> &out); // everything that can be selected
enum ZheButtonKind { ZHE_BUTTON_OTHER, ZHE_BUTTON_UNIT, ZHE_BUTTON_BUILDING, ZHE_BUTTON_UPGRADE };
struct ZheButton { int slot, kind, thing, cost; bool available; char name[64]; char label[64]; };
void zheButtons(uint32_t object, std::vector<ZheButton> &out);
struct ZhePlayer { int slot; int money; int powerMade, powerUsed; char side[32]; };
bool zhePlayer(ZhePlayer &out);

// Orders of the local player. They run on every machine in the same turn, and apply to the last selection.
bool zheSelect(const std::vector<uint32_t> &objects);
bool zheMove(float x, float z);
bool zheAttackMove(float x, float z);
bool zheAttack(uint32_t object);
bool zheStop();
bool zheSell();
bool zheRally(uint32_t building, float x, float z);
bool zheProduce(int thing);
bool zheUpgrade(uint32_t object, int upgrade);
bool zheCanPlace(uint32_t builder, int thing, float x, float z, float angle);
std::vector<int> zheOrderTypes();
bool zheRawOrder(const std::vector<uint8_t> &bytes); // for testing how damaged orders are handled
bool zheConstruct(int thing, float x, float z, float angle);

uint32_t zheChecksum();
// Advances animations and collects everything visible within the circle. Call once after each step.
void zheScene(float milliseconds, float x, float z, float radius, ZheScene &out);
// The same while the whole game runs (zhe_app.h), which does the advancing itself.
void zheWorld(float x, float z, float radius, ZheScene &out);
bool zheMesh(int mesh, ZheMesh &out);
bool zheTerrain(ZheTerrain &out);
bool zheTerrainPixels(int cellX, int cellY, int pixels, uint8_t *rgb); // pixels*pixels*3 bytes, top row first
// The ground as the original draws it: four points for each cell, up to three textures (layers of zheGroundLayers) blended over each other.
// layers: number of the first, second and third. blend: how much the second and the third cover, 0 to 255.
struct ZheGroundPiece { std::vector<float> positions, normals, uvs[3]; std::vector<uint8_t> layers, blend; std::vector<int32_t> indices; };
bool zheGroundPiece(int cellX, int cellY, int cells, ZheGroundPiece &out);
struct ZheGroundLayers { std::vector<int> sizes; /* of each texture; at most two different ones */ std::vector<std::vector<uint8_t>> rgba; int plain = 0, blended = 0, third = 0, stretched = 0, edges = 0; /* cells of each kind; edges have a drawn border that is not shown */ };
bool zheGroundLayers(ZheGroundLayers &out); // call before zheGroundPiece
void zheWater(std::vector<ZheWater> &out);
// The water that three missions let move (a dam breaks): the height of every point of a grid, the place of the first point, and the
// way to the next one in a row and to the next row. shows: some of it is above the ground. False: this map has none.
struct ZheMovingWater { int perRow = 0; bool moving = false, shows = false; float first[3], along[2], across[2]; /* x, z */ std::vector<float> heights; };
bool zheMovingWater(ZheMovingWater &out);
// The water gets more solid with its depth: depth / fullDepth, up to opacity.
struct ZheWaterLook { std::string texture; float color[3]; float fullDepth, opacity; bool additive; };
void zheWaterLook(ZheWaterLook &out);
// The sky around the camera, which some missions switch on: a mesh, its height, and the texture that this map puts in place of each of its own.
struct ZheSky { int mesh = -1; float height = 0; std::vector<std::pair<std::string, std::string>> textures; };
bool zheSky(ZheSky &out); // false while it is off
// What scripts do to the whole picture: a fade (1 add, 2 subtract, 3 saturate, 4 multiply), black and white (times a colour) and motion blur.
struct ZheScreen { int fade = 0; float fadeValue = 0; float gray = 0; float grayColor[3] = {1, 1, 1};
	int blur = 0; bool blurAdds = false; uint32_t blurScene = 0; /* motion blur, 0 to 60, of a still picture that is taken when blurScene changes */ };
void zheScreen(ZheScreen &out);
// Snow or rain in a box around the camera, as the map sets it. size: of a flake, as the width at distance 1 in heights of the picture; least and most in pixels.
struct ZheSnow { std::string texture; float box = 0, spacing = 1, velocity = 0, sway = 0, swayX = 0, swayY = 0, size = 0, least = 0, most = 0; };
bool zheSnow(ZheSnow &out); // false: none on this map
float zheSnowTime();        // seconds, less than 0 while it is switched off
// Waves at the shore: x, level, y, direction x and y, time offset in ms, kind, 1 for a mirrored picture
void zheWaves(std::vector<float> &out);
// How much the player sees of each square of the map, 0 to 255, rows go up in the engine's y. One more square on each side is the land
// beyond the map; the one after the first in both directions is at the map's corner.
struct ZheFog { int width = 0, height = 0; float cellSize = 0; std::vector<uint8_t> levels; };
bool zheFog(ZheFog &out);
// Ambient light, then up to 3 lights with the direction they shine in. First for the ground, then for objects.
struct ZheLight { float color[3]; float direction[3]; };
struct ZheLights { float shadow[3] = {1, 1, 1}; /* what a shadow leaves of the light */ float ambient[2][3]; ZheLight lights[2][3]; float infantry = 1; /* times the lamps, up to full brightness */ std::string clouds, pattern; }; // textures over the ground: moving shadows, and one against repetition
void zheLights(ZheLights &out);
// A texture as the engine would find it, compressed (dds) or not (tga).
bool zheReadTexture(const std::string &name, std::vector<uint8_t> &out, bool &dds);
bool zheReadFile(const char *name, std::vector<uint8_t> &out);
