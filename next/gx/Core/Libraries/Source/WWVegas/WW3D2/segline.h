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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : G                                                            *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/segline.h                              $*
 *                                                                                             *
 *                      $Author:: Greg_h                                                      $*
 *                                                                                             *
 *                     $Modtime:: 6/13/01 4:09p                                               $*
 *                                                                                             *
 *                    $Revision:: 12                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "rendobj.h"
#include "WW3D2/shader.h"
#include "WWLib/simplevec.h"
#include "seglinerenderer.h"


class TextureClass;

/*
** SegmentedLineClass -- a render object for rendering thick segmented lines.
*/
class SegmentedLineClass : public RenderObjClass
{
	public:

		SegmentedLineClass();
		SegmentedLineClass(const SegmentedLineClass & src);
		SegmentedLineClass & operator = (const SegmentedLineClass &that);
		virtual ~SegmentedLineClass() override;

		/*
		** SegmentedLineClass interface:
		*/

		// These are segment points, and include the start and end point of the
		// entire line. Therefore there must be at least two.
		void					Set_Points(unsigned int num_points, Vector3 *locs);
		int					Get_Num_Points();

		// Get object-space location for a given point.
		void					Get_Point_Location(unsigned int point_idx, Vector3 &loc);


		// Get/set global properties (which affect all line segments)
		TextureClass *		Get_Texture();
		ShaderClass			Get_Shader();

		float					Get_Width();
		void					Get_Color(Vector3 &color);
		float					Get_Opacity();
		SegLineRendererClass::TextureMapMode		Get_Texture_Mapping_Mode();
		float					Get_Texture_Tile_Factor();
		Vector2				Get_UV_Offset_Rate();

		void					Set_Texture(TextureClass *texture);
		void					Set_Shader(ShaderClass shader);
		void					Set_Width(float width);
		void					Set_Color(const Vector3 &color);
		void					Set_Texture_Mapping_Mode(SegLineRendererClass::TextureMapMode mode);
		// WARNING! Do NOT set the tile factor to be too high (should be less than 8) or negative
		//performance impact will result!
		void					Set_Texture_Tile_Factor(float factor);
		void					Set_UV_Offset_Rate(const Vector2 &rate);

		/////////////////////////////////////////////////////////////////////////////
		// Render Object Interface - Cloning and Identification
		/////////////////////////////////////////////////////////////////////////////
		virtual RenderObjClass *	Clone() const override;
		virtual int						Class_ID()	const override { return CLASSID_SEGLINE; }
		virtual int						Get_Num_Polys() const override;


		/////////////////////////////////////////////////////////////////////////////
		// Render Object Interface - Bounding Volumes
		/////////////////////////////////////////////////////////////////////////////
		virtual void					Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const override;
		virtual void					Get_Obj_Space_Bounding_Box(AABoxClass & box) const override;

		/////////////////////////////////////////////////////////////////////////////
		// Render Object Interface - Predictive LOD
		/////////////////////////////////////////////////////////////////////////////
		virtual void					Prepare_LOD(CameraClass &camera) override;
		virtual float					Get_Cost() const override;
		virtual void					Set_LOD_Level(int lod) override;
		virtual int						Get_LOD_Count() const override;

		/////////////////////////////////////////////////////////////////////////////
		// Render Object Interface - Attributes, Options, Properties, etc
		/////////////////////////////////////////////////////////////////////////////
//		virtual void					Set_Texture_Reduction_Factor(float trf);

		///////////////////////////////////////////////////////////////////////////////////////////////////////////////
		// Render Object Interface - Collision Detection
		///////////////////////////////////////////////////////////////////////////////////////////////////////////////
		virtual bool					Cast_Ray(RayCollisionTestClass & raytest) override;

	protected:


	private:

		// Subdivision properties
		unsigned int					MaxSubdivisionLevels;

		// Normalized screen area - used for LOD purposes
		float								NormalizedScreenArea;

		// Per-point location array
		SimpleDynVecClass<Vector3>	PointLocations;

		// LineRenderer, contains most of the line settings.
		SegLineRendererClass		LineRenderer;
};
