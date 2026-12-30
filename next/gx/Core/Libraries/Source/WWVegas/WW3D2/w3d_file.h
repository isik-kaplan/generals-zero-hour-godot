/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// Coldwake: what a W3D file holds, as far as the game reads it. Cut down from EA's w3d_file.h.
#pragma once

#include "WWLib/always.h"
#include "WWLib/bittype.h"
#include "WWLib/iostruct.h"

#define W3D_MAKE_VERSION(major, minor) (((major) << 16) | (minor))
#define W3D_NAME_LEN 16

enum // kinds of chunks
{
	W3D_CHUNK_MESH = 0x000,
		W3D_CHUNK_VERTICES = 0x002,
		W3D_CHUNK_VERTEX_NORMALS = 0x003,
		W3D_CHUNK_VERTEX_INFLUENCES = 0x00E,
		W3D_CHUNK_MESH_HEADER3 = 0x01F,
		W3D_CHUNK_TRIANGLES = 0x020,
		W3D_CHUNK_PRELIT_UNLIT = 0x023,
		W3D_CHUNK_PRELIT_VERTEX = 0x024,
		W3D_CHUNK_PRELIT_LIGHTMAP_MULTI_PASS = 0x025,
		W3D_CHUNK_MATERIAL_INFO = 0x028,
		W3D_CHUNK_SHADERS = 0x029,
		W3D_CHUNK_VERTEX_MATERIALS = 0x02A,
			W3D_CHUNK_VERTEX_MATERIAL_INFO = 0x02D,
			W3D_CHUNK_VERTEX_MAPPER_ARGS0 = 0x02E,
			W3D_CHUNK_VERTEX_MAPPER_ARGS1 = 0x02F,
		W3D_CHUNK_TEXTURES = 0x030,
			W3D_CHUNK_TEXTURE = 0x031,
			W3D_CHUNK_TEXTURE_NAME = 0x032,
			W3D_CHUNK_TEXTURE_INFO = 0x033,
		W3D_CHUNK_MATERIAL_PASS = 0x038,
			W3D_CHUNK_VERTEX_MATERIAL_IDS = 0x039,
			W3D_CHUNK_SHADER_IDS = 0x03A,
			W3D_CHUNK_DCG = 0x03B,
			W3D_CHUNK_DIG = 0x03C,
			W3D_CHUNK_TEXTURE_STAGE = 0x048,
				W3D_CHUNK_TEXTURE_IDS = 0x049,
				W3D_CHUNK_STAGE_TEXCOORDS = 0x04A,
	W3D_CHUNK_HIERARCHY = 0x100,
		W3D_CHUNK_HIERARCHY_HEADER = 0x101,
		W3D_CHUNK_PIVOTS = 0x102,
	W3D_CHUNK_ANIMATION = 0x200,
		W3D_CHUNK_ANIMATION_HEADER = 0x201,
		W3D_CHUNK_ANIMATION_CHANNEL = 0x202,
		W3D_CHUNK_BIT_CHANNEL = 0x203,
	W3D_CHUNK_COMPRESSED_ANIMATION = 0x280,
		W3D_CHUNK_COMPRESSED_ANIMATION_HEADER = 0x281,
		W3D_CHUNK_COMPRESSED_ANIMATION_CHANNEL = 0x282,
		W3D_CHUNK_COMPRESSED_BIT_CHANNEL = 0x283,
	W3D_CHUNK_EMITTER = 0x500,
		W3D_CHUNK_EMITTER_HEADER = 0x501,
	W3D_CHUNK_AGGREGATE = 0x600,
		W3D_CHUNK_AGGREGATE_HEADER = 0x601,
		W3D_CHUNK_AGGREGATE_INFO = 0x602,
	W3D_CHUNK_HLOD = 0x700,
		W3D_CHUNK_HLOD_HEADER = 0x701,
		W3D_CHUNK_HLOD_LOD_ARRAY = 0x702,
			W3D_CHUNK_HLOD_SUB_OBJECT_ARRAY_HEADER = 0x703,
			W3D_CHUNK_HLOD_SUB_OBJECT = 0x704,
		W3D_CHUNK_HLOD_AGGREGATE_ARRAY = 0x705,
	W3D_CHUNK_BOX = 0x740,
	W3D_CHUNK_NULL_OBJECT = 0x750,
};

typedef IOVector3Struct W3dVectorStruct;
typedef IOQuaternionStruct W3dQuaternionStruct;
struct W3dTexCoordStruct { float32 U, V; };
struct W3dRGBStruct { uint8 R, G, B, pad; };
struct W3dRGBAStruct { uint8 R, G, B, A; };

// ---- materials

struct W3dMaterialInfoStruct { uint32 PassCount, VertexMaterialCount, ShaderCount, TextureCount; };

#define W3DVERTMAT_USE_DEPTH_CUE 0x00000001
#define W3DVERTMAT_COPY_SPECULAR_TO_DIFFUSE 0x00000004
#define W3DVERTMAT_STAGE0_MAPPING_MASK 0x00FF0000
#define W3DVERTMAT_STAGE1_MAPPING_MASK 0x0000FF00
struct W3dVertexMaterialStruct
{
	uint32 Attributes;
	W3dRGBStruct Ambient, Diffuse, Specular, Emissive;
	float32 Shininess, Opacity, Translucency;
};

struct W3dShaderStruct
{
	uint8 DepthCompare, DepthMask, ColorMask, DestBlend, FogFunc, PriGradient, SecGradient, SrcBlend, Texturing, DetailColorFunc, DetailAlphaFunc, ShaderPreset,
		AlphaTest, PostDetailColorFunc, PostDetailAlphaFunc, pad;
};

#define W3DTEXTURE_NO_LOD 0x0004
#define W3DTEXTURE_CLAMP_U 0x0008
#define W3DTEXTURE_CLAMP_V 0x0010
#define W3DTEXTURE_MIP_LEVELS_MASK 0x00c0
#define W3DTEXTURE_MIP_LEVELS_2 0x0040
#define W3DTEXTURE_MIP_LEVELS_3 0x0080
#define W3DTEXTURE_MIP_LEVELS_4 0x00c0
struct W3dTextureInfoStruct { uint16 Attributes, AnimType; uint32 FrameCount; float32 FrameRate; };

// ---- meshes

struct W3dTriStruct { uint32 Vindex[3], Attributes; W3dVectorStruct Normal; float32 Dist; };
typedef enum { SURFACE_TYPE_DEFAULT = 13 } W3D_SURFACE_TYPES;

#define W3D_MESH_FLAG_COLLISION_TYPE_MASK 0x00000FF0
#define W3D_MESH_FLAG_COLLISION_TYPE_SHIFT 4
#define W3D_MESH_FLAG_HIDDEN 0x00001000
#define W3D_MESH_FLAG_TWO_SIDED 0x00002000
#define OBSOLETE_W3D_MESH_FLAG_LIGHTMAPPED 0x00004000
#define W3D_MESH_FLAG_CAST_SHADOW 0x00008000
#define W3D_MESH_FLAG_GEOMETRY_TYPE_MASK 0x00FF0000
#define W3D_MESH_FLAG_GEOMETRY_TYPE_CAMERA_ALIGNED 0x00010000
#define W3D_MESH_FLAG_GEOMETRY_TYPE_SKIN 0x00020000
#define W3D_MESH_FLAG_GEOMETRY_TYPE_CAMERA_ORIENTED 0x00060000
#define W3D_MESH_FLAG_PRELIT_MASK 0x0F000000
#define W3D_MESH_FLAG_PRELIT_VERTEX 0x02000000
#define W3D_MESH_FLAG_PRELIT_LIGHTMAP_MULTI_PASS 0x04000000
#define W3D_MESH_FLAG_NPATCHABLE 0x20000000
#define SORT_LEVEL_NONE 0
struct W3dMeshHeader3Struct
{
	uint32 Version, Attributes;
	char MeshName[W3D_NAME_LEN], ContainerName[W3D_NAME_LEN];
	uint32 NumTris, NumVertices, NumMaterials, NumDamageStages;
	sint32 SortLevel;
	uint32 PrelitVersion, FutureCounts[1], VertexChannels, FaceChannels;
	W3dVectorStruct Min, Max, SphCenter;
	float32 SphRadius;
};
struct W3dVertInfStruct { uint16 BoneIdx; uint8 Pad[6]; };

// ---- skeletons and animations

struct W3dHierarchyStruct { uint32 Version; char Name[W3D_NAME_LEN]; uint32 NumPivots; W3dVectorStruct Center; };
struct W3dPivotStruct
{
	char Name[W3D_NAME_LEN];
	uint32 ParentIdx; // 0xffffffff: none
	W3dVectorStruct Translation, EulerAngles;
	W3dQuaternionStruct Rotation;
};

struct W3dAnimHeaderStruct { uint32 Version; char Name[W3D_NAME_LEN], HierarchyName[W3D_NAME_LEN]; uint32 NumFrames, FrameRate; };
struct W3dCompressedAnimHeaderStruct { uint32 Version; char Name[W3D_NAME_LEN], HierarchyName[W3D_NAME_LEN]; uint32 NumFrames; uint16 FrameRate, Flavor; };
enum { ANIM_CHANNEL_X, ANIM_CHANNEL_Y, ANIM_CHANNEL_Z, ANIM_CHANNEL_Q = 6 };
enum { ANIM_FLAVOR_TIMECODED, ANIM_FLAVOR_ADAPTIVE_DELTA };
enum { BIT_CHANNEL_VIS };
struct W3dAnimChannelStruct { uint16 FirstFrame, LastFrame, VectorLen, Flags, Pivot, pad; float32 Data[1]; }; // (LastFrame - FirstFrame + 1) * VectorLen numbers
struct W3dBitChannelStruct { uint16 FirstFrame, LastFrame, Flags, Pivot; uint8 DefaultVal, Data[1]; }; // a bit for each frame
#define W3D_TIMECODED_BINARY_MOVEMENT_FLAG 0x80000000 // in the time: jump there, do not glide
struct W3dTimeCodedAnimChannelStruct { uint32 NumTimeCodes; uint16 Pivot; uint8 VectorLen, Flags; uint32 Data[1]; }; // each a time and VectorLen numbers
#define W3D_TIMECODED_BIT_MASK 0x80000000 // in the time: the state from there on
struct W3dTimeCodedBitChannelStruct { uint32 NumTimeCodes; uint16 Pivot; uint8 Flags, DefaultVal; uint32 Data[1]; };
struct W3dAdaptiveDeltaAnimChannelStruct { uint32 NumFrames; uint16 Pivot; uint8 VectorLen, Flags; float Scale; uint32 Data[1]; };

// ---- models made of parts

struct W3dEmitterHeaderStruct { uint32 Version; char Name[W3D_NAME_LEN]; };
struct W3dAggregateHeaderStruct { uint32 Version; char Name[W3D_NAME_LEN]; };
struct W3dAggregateInfoStruct { char BaseModelName[W3D_NAME_LEN * 2]; uint32 SubobjectCount; };
struct W3dAggregateSubobjectStruct { char SubobjectName[W3D_NAME_LEN * 2], BoneName[W3D_NAME_LEN * 2]; };
struct W3dHLodHeaderStruct { uint32 Version, LodCount; char Name[W3D_NAME_LEN], HierarchyName[W3D_NAME_LEN]; };
struct W3dHLodArrayHeaderStruct { uint32 ModelCount; float32 MaxScreenSize; };
struct W3dHLodSubObjectStruct { uint32 BoneIndex; char Name[W3D_NAME_LEN * 2]; };

#define W3D_BOX_ATTRIBUTE_ORIENTED 0x00000001
#define W3D_BOX_ATTRIBUTE_COLLISION_TYPE_MASK 0x00000FF0
#define W3D_BOX_ATTRIBUTE_COLLISION_TYPE_SHIFT 4
struct W3dBoxStruct { uint32 Version, Attributes; char Name[2 * W3D_NAME_LEN]; W3dRGBStruct Color; W3dVectorStruct Center, Extent; };
struct W3dNullObjectStruct { uint32 Version, Attributes, pad[2]; char Name[2 * W3D_NAME_LEN]; };

static_assert(sizeof(W3dMeshHeader3Struct) == 116 && sizeof(W3dVertexMaterialStruct) == 32 && sizeof(W3dShaderStruct) == 16 && sizeof(W3dTriStruct) == 32 && sizeof(W3dTextureInfoStruct) == 12, "as in the files");
static_assert(sizeof(W3dPivotStruct) == 60 && sizeof(W3dHierarchyStruct) == 36 && sizeof(W3dAnimHeaderStruct) == 44 && sizeof(W3dCompressedAnimHeaderStruct) == 44 && sizeof(W3dBoxStruct) == 68, "as in the files");
