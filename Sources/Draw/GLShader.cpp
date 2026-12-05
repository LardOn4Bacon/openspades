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

#include <cstring>

#include "GLShader.h"
#include <Core/Debug.h>
#include <Core/Exception.h>

namespace spades {
	namespace draw {
		GLShader::GLShader(IGLDevice &dev, Type type) : device(dev), compiled(false), shaderType(type) {
			SPADES_MARK_FUNCTION();

			switch (type) {
				case VertexShader: handle = device.CreateShader(IGLDevice::VertexShader); break;
				case GeometryShader: handle = device.CreateShader(IGLDevice::GeometryShader); break;
				case FragmentShader: handle = device.CreateShader(IGLDevice::FragmentShader); break;
				default: SPInvalidEnum("type", type);
			}
		}
		GLShader::~GLShader() {
			SPADES_MARK_FUNCTION();

			device.DeleteShader(handle);
		}

		void GLShader::AddSource(const std::string &src) {
			SPADES_MARK_FUNCTION();

			sources.push_back(src);
		}

		void GLShader::Compile() {
			SPADES_MARK_FUNCTION();

			std::vector<const char *> srcs;
			std::vector<int> lens;
			std::string rewritten;

			// The game's shaders are GLSL 1.20. A core profile does not provide
			// gl_FragColor, varying, or texture2D. #extension lines have to stay
			// above any real declaration, so they are lifted out of the source.
			if (device.IsCoreProfile() && shaderType != GeometryShader) {
				std::string extensions;
				std::string body;
				for (size_t i = 0; i < sources.size(); i++) {
					const std::string &src = sources[i];
					size_t pos = 0;
					while (pos < src.size()) {
						size_t end = src.find('\n', pos);
						if (end == std::string::npos)
							end = src.size();
						std::string line = src.substr(pos, end - pos);
						size_t hash = line.find_first_not_of(" \t");
						if (hash != std::string::npos &&
						    line.compare(hash, 10, "#extension") == 0)
							extensions += line + "\n";
						else
							body += line + "\n";
						pos = end < src.size() ? end + 1 : end;
					}
				}
				rewritten = "#version 150 core\n";
				if (shaderType == VertexShader) {
					rewritten += "#define attribute in\n"
					             "#define varying out\n";
				} else {
					rewritten += "#define varying in\n";
				}
				rewritten += "#define texture2D texture\n"
				             "#define texture3D texture\n"
				             "#define texture2DArray texture\n"
				             "#define texture2DArrayLod textureLod\n"
				             "#define texture2DProj textureProj\n"
				             "#define shadow2D(s,c) vec4(texture(s,c))\n";
				rewritten += extensions;
				// Only the compilation unit that writes gl_FragColor declares
				// the output. Helper units redeclare it otherwise, which a
				// strict linker treats as a second fragment output.
				if (shaderType == FragmentShader &&
				    body.find("gl_FragColor") != std::string::npos) {
					rewritten += "out vec4 spadesFragColor;\n"
					             "#define gl_FragColor spadesFragColor\n";
				}
				rewritten += body;
				srcs.push_back(rewritten.c_str());
				lens.push_back(static_cast<int>(rewritten.size()));
			} else {
				for (size_t i = 0; i < sources.size(); i++) {
					srcs.push_back(sources[i].c_str());
					lens.push_back(static_cast<int>(sources[i].size()));
				}
			}

			device.ShaderSource(handle, static_cast<IGLDevice::Sizei>(srcs.size()), srcs.data(),
			                    lens.data());

			device.CompileShader(handle);

			if (device.GetShaderInteger(handle, IGLDevice::CompileStatus) == 0) {
				// error
				std::vector<char> errMsg;
				errMsg.resize(device.GetShaderInteger(handle, IGLDevice::InfoLogLength) + 1);

				IGLDevice::Sizei outLen;
				device.GetShaderInfoLog(handle, static_cast<IGLDevice::Sizei>(errMsg.size()),
				                        &outLen, errMsg.data());
				errMsg[outLen] = 0;

				std::string src;
				for (size_t i = 0; i < sources.size(); i++) {
					src += sources[i];
				}

				std::string err = errMsg.data();
				SPRaise("Error while compiling a shader:\n\n%s\n\n"
				        "Shader source:\n\n%s\n",
				        errMsg.data(), src.substr(0, 500).c_str());
			}

			compiled = true;
		}
	} // namespace draw
} // namespace spades
