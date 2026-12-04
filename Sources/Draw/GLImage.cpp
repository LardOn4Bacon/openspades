/*
 Copyright (c) 2013 yvt

 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.

 */

#include "GLImage.h"
#include <Core/Bitmap.h>
#include <Core/Debug.h>

#include <algorithm>
#include <vector>

namespace spades {
	namespace draw {
		static std::vector<GLImage *> &LiveImages() {
			static std::vector<GLImage *> images;
			return images;
		}

		GLImage::GLImage(IGLDevice::UInteger texObj, IGLDevice *dev, float w, float h,
		                 bool autoDelete)
		    : device(dev),
		      tex(texObj),
		      width(w),
		      height(h),
		      invWidth(1.f / w),
		      invHeight(1.f / h),
		      autoDelete(autoDelete) {
			SPADES_MARK_FUNCTION();
			valid = true;
			LiveImages().push_back(this);
		}
		GLImage::~GLImage() {
			SPADES_MARK_FUNCTION();
			auto &images = LiveImages();
			images.erase(std::remove(images.begin(), images.end(), this), images.end());
			if (valid) {
				Invalidate();
			}
		}
		void GLImage::MakeSureValid() {
			if (!valid) {
				SPRaise("Attempted to use an invalid image.");
			}
		}
		void GLImage::TextureDeleted(IGLDevice *dev, IGLDevice::UInteger texture) {
			if (texture == 0 || dev == nullptr)
				return;
			// Copy: Invalidate is not called here, but a later delete can re-enter.
			// Texture ids are per GL context. An image on another device can
			// legally use the same number.
			std::vector<GLImage *> images = LiveImages();
			for (GLImage *img : images) {
				if (img->device != dev || img->tex != texture)
					continue;
				if (img->valid) {
					static int logs = 0;
					if (logs < 8) {
						++logs;
						SPLog("Image texture %u deleted while the image is still alive",
						      (unsigned)texture);
					}
				}
				img->valid = false;
				img->tex = 0;
				img->autoDelete = false;
			}
		}
		void GLImage::Bind(IGLDevice::Enum target) {
			SPADES_MARK_FUNCTION();
			if (!valid || tex == 0) {
				static int logs = 0;
				if (logs < 8) {
					++logs;
					SPLog("Skipping bind of an image whose texture is gone");
				}
				device->BindTexture(target, 0);
				return;
			}
			device->BindTexture(target, tex);
		}

		Handle<GLImage> GLImage::FromBitmap(spades::Bitmap &bmp, spades::draw::IGLDevice *dev) {
			SPADES_MARK_FUNCTION();

			IGLDevice::UInteger tex;
			tex = dev->GenTexture();
			dev->BindTexture(IGLDevice::Texture2D, tex);
			dev->TexImage2D(IGLDevice::Texture2D, 0, IGLDevice::RGBA8, bmp.GetWidth(),
			                bmp.GetHeight(), 0, IGLDevice::RGBA, IGLDevice::UnsignedByte,
			                bmp.GetPixels());
			dev->TexParamater(IGLDevice::Texture2D, IGLDevice::TextureMagFilter, IGLDevice::Linear);
			dev->TexParamater(IGLDevice::Texture2D, IGLDevice::TextureMinFilter,
			                  IGLDevice::LinearMipmapNearest);
			dev->TexParamater(IGLDevice::Texture2D, IGLDevice::TextureWrapS, IGLDevice::Repeat);
			dev->TexParamater(IGLDevice::Texture2D, IGLDevice::TextureWrapT, IGLDevice::Repeat);
			dev->GenerateMipmap(IGLDevice::Texture2D);
			return Handle<GLImage>::New(tex, dev, (float)bmp.GetWidth(), (float)bmp.GetHeight());
		}

		void GLImage::SubImage(spades::Bitmap *bmp, int x, int y) {
			MakeSureValid();
			Bind(IGLDevice::Texture2D);
			device->TexSubImage2D(IGLDevice::Texture2D, 0, x, y, bmp->GetWidth(), bmp->GetHeight(),
			                      IGLDevice::RGBA, IGLDevice::UnsignedByte, bmp->GetPixels());
		}

		// TODO: Make sure this method is called even for `GLImage`s created via
		//       `GLRenderer::CreateImage`. Otherwise, `GLImage` outliving the
		//		 originating `GLRenderer` will cause a use-after-free in its
		//		 destructor.
		void GLImage::Invalidate() {
			SPADES_MARK_FUNCTION();
			if (!valid)
				return;
			valid = false;
			IGLDevice::UInteger id = tex;
			tex = 0;
			bool del = autoDelete;
			autoDelete = false;
			// tex is already 0, so TextureDeleted will not see this image.
			if (del && id != 0)
				device->DeleteTexture(id);
		}
	} // namespace draw
} // namespace spades
