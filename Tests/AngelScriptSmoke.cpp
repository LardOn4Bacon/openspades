/*
 Copyright (c) 2026 the OpenSpades contributors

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

// Calls native functions from AngelScript the way the menus do: integers past
// the register file, floats, a 3-float value type, a thiscall method, and
// std::string. On Linux aarch64 this fails if as_config.h selects AS_X64_GCC.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include <angelscript.h>

#include "scriptstdstring.h"

namespace {

int g_failures = 0;

void Fail(const char *what) {
	std::fprintf(stderr, "FAIL: %s\n", what);
	++g_failures;
}

void MessageCallback(const asSMessageInfo *msg, void *) {
	const char *kind = "info";
	if (msg->type == asMSGTYPE_ERROR)
		kind = "error";
	else if (msg->type == asMSGTYPE_WARNING)
		kind = "warning";
	std::fprintf(stderr, "%s (%d,%d) %s: %s\n", msg->section, msg->row, msg->col, kind,
	             msg->message);
}

int Sum9(int a, int b, int c, int d, int e, int f, int g, int h, int i) {
	return a + b + c + d + e + f + g + h + i;
}

float SumFloat9(float a, float b, float c, float d, float e, float f, float g, float h, float i) {
	return a + b + c + d + e + f + g + h + i;
}

float Mix(int a, float b, int c, float d) { return static_cast<float>(a) + b + static_cast<float>(c) + d; }

struct Vec3 {
	float x, y, z;
};

Vec3 MakeVec(float x, float y, float z) {
	Vec3 v;
	v.x = x;
	v.y = y;
	v.z = z;
	return v;
}

float SumVal(Vec3 v) { return v.x + v.y + v.z; }

struct Counter {
	int value;
	int Add(int x) {
		value += x;
		return value;
	}
};

std::string Shout(const std::string &text) { return text + "!"; }

struct Shape {
	virtual int Id() { return 1; }
	virtual ~Shape() {}
};
struct Circle : Shape {
	int Id() override { return 7; }
};
Circle g_circle;
Shape *CirclePtr() { return &g_circle; }

// A font held by a script object. AddRef and Release are virtual, matching
// asCScriptObject. The GC calls those through CallObjectMethod. If that
// call misses the vtable, a live script object is treated as garbage and
// its ReleaseAllHandles drops the font.
struct Font {
	static int live;
	int refs;
	Font() : refs(1) { ++live; }
	virtual ~Font() { --live; }
	virtual void AddRef() { ++refs; }
	virtual void Release() {
		if (--refs == 0)
			delete this;
	}
};

int Font::live = 0;
asIScriptEngine *g_engine = nullptr;

Font *FontFactory() { return new Font(); }

void ForceGC() {
	// FULL_CYCLE alone detects and destroys. DESTROY_GARBAGE without
	// DETECT_GARBAGE skips the cycle walk and only frees refcount-1 objects.
	for (int i = 0; i < 4; ++i)
		g_engine->GarbageCollect(asGC_FULL_CYCLE | asGC_DETECT_GARBAGE | asGC_DESTROY_GARBAGE);
}

int FontLive() { return Font::live; }

int RunScript(asIScriptEngine *engine) {
	const char *code = R"AS(
        int Main() {
            if (Sum9(1,2,3,4,5,6,7,8,9) != 45)
                return 1;
            if (SumFloat9(1,2,3,4,5,6,7,8,9) != 45.0f)
                return 2;
            if (Mix(10, 0.5f, 3, 1.5f) != 15.0f)
                return 3;
            Vec3 v = MakeVec(1.0f, 2.0f, 3.0f);
            if (v.x != 1.0f || v.y != 2.0f || v.z != 3.0f)
                return 4;
            if (SumVal(v) != 6.0f)
                return 5;
            Counter c;
            c.value = 10;
            if (c.Add(5) != 15)
                return 6;
            if (c.Add(7) != 22)
                return 7;
            if (Shout("menu") != "menu!")
                return 8;
            Shape@ shape = CirclePtr();
            if (shape.Id() != 7)
                return 9;

            // A live script object holds a font. A second pair forms a cycle
            // and is dropped. The GC must collect the cycle and leave the
            // live font in place.
            @g_kept = Font();
            Holder@ holder = Holder();
            @holder.font = g_kept;
            ForceGC();
            if (holder.font is null || g_kept is null)
                return 20;
            if (FontLive() != 1)
                return 21;
            if (MakeCycle() != 3)
                return 22;
            return 0;
        }
        Font@ g_kept;
        int MakeCycle() {
            Link@ x = Link();
            Link@ y = Link();
            @x.font = Font();
            @y.font = Font();
            @x.next = y;
            @y.next = x;
            return FontLive();
        }
        class Holder {
            Font@ font;
        }
        class Link {
            Link@ next;
            Font@ font;
        }
        int Add(int a, int b) { return a + b; }
        float AddF(float a, float b) { return a + b; }
    )AS";

	asIScriptModule *mod = engine->GetModule("smoke", asGM_ALWAYS_CREATE);
	mod->AddScriptSection("smoke.as", code);
	if (mod->Build() < 0) {
		Fail("script build");
		return 1;
	}

	asIScriptContext *ctx = engine->CreateContext();
	asIScriptFunction *fn = mod->GetFunctionByDecl("int Main()");
	if (!fn) {
		Fail("missing Main");
		ctx->Release();
		return 1;
	}
	ctx->Prepare(fn);
	int exec = ctx->Execute();
	if (exec != asEXECUTION_FINISHED) {
		std::fprintf(stderr, "Main execute state %d exception %s\n", exec,
		             ctx->GetExceptionString() ? ctx->GetExceptionString() : "");
		Fail("Main did not finish");
		ctx->Release();
		return 1;
	}
	int codeResult = static_cast<int>(ctx->GetReturnDWord());
	ctx->Release();
	ctx = nullptr;
	// Locals are gone. The global handle still owns one font. The cycle
	// must be collected, and that collection must not take the live font.
	ForceGC();
	if (Font::live != 1) {
		std::fprintf(stderr, "fonts still live after GC: %d\n", Font::live);
		Fail("GC collected a live font or kept a dead cycle");
	}
	if (codeResult != 0) {
		std::fprintf(stderr, "Main returned %d\n", codeResult);
		Fail("native call mismatch");
	}

	ctx = engine->CreateContext();
	fn = mod->GetFunctionByDecl("int Add(int, int)");
	ctx->Prepare(fn);
	ctx->SetArgDWord(0, 20);
	ctx->SetArgDWord(1, 22);
	if (ctx->Execute() != asEXECUTION_FINISHED || ctx->GetReturnDWord() != 42)
		Fail("script int call from C++");

	fn = mod->GetFunctionByDecl("float AddF(float, float)");
	ctx->Prepare(fn);
	ctx->SetArgFloat(0, 1.5f);
	ctx->SetArgFloat(1, 2.25f);
	if (ctx->Execute() != asEXECUTION_FINISHED ||
	    std::fabs(ctx->GetReturnFloat() - 3.75f) > 0.001f)
		Fail("script float call from C++");

	if (ctx)
		ctx->Release();
	return g_failures ? 1 : 0;
}

} // namespace

int main() {
	const char *options = asGetLibraryOptions();
	std::printf("AngelScript %s\noptions:%s\n", asGetLibraryVersion(), options);

#if defined(__aarch64__)
	if (std::strstr(options, "AS_ARM64") == nullptr)
		Fail("aarch64 did not select AS_ARM64");
	if (std::strstr(options, "AS_X64_GCC") != nullptr)
		Fail("aarch64 selected AS_X64_GCC");
	if (std::strstr(options, "AS_MAX_PORTABILITY") != nullptr)
		Fail("aarch64 fell back to AS_MAX_PORTABILITY");
#elif defined(__x86_64__)
	if (std::strstr(options, "AS_X64_GCC") == nullptr && std::strstr(options, "AS_X64_MSVC") == nullptr)
		Fail("x86_64 did not select an x64 convention");
#endif

	asIScriptEngine *engine = asCreateScriptEngine(ANGELSCRIPT_VERSION);
	if (!engine) {
		Fail("asCreateScriptEngine");
		return 1;
	}
	engine->SetMessageCallback(asFUNCTION(MessageCallback), nullptr, asCALL_CDECL);
	RegisterStdString(engine);

	int r = 0;
	r |= engine->RegisterGlobalFunction("int Sum9(int,int,int,int,int,int,int,int,int)",
	                                    asFUNCTION(Sum9), asCALL_CDECL);
	r |= engine->RegisterGlobalFunction(
	  "float SumFloat9(float,float,float,float,float,float,float,float,float)", asFUNCTION(SumFloat9),
	  asCALL_CDECL);
	r |= engine->RegisterGlobalFunction("float Mix(int, float, int, float)", asFUNCTION(Mix),
	                                    asCALL_CDECL);
	r |= engine->RegisterObjectType(
	  "Vec3", sizeof(Vec3), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLFLOATS);
	r |= engine->RegisterObjectProperty("Vec3", "float x", asOFFSET(Vec3, x));
	r |= engine->RegisterObjectProperty("Vec3", "float y", asOFFSET(Vec3, y));
	r |= engine->RegisterObjectProperty("Vec3", "float z", asOFFSET(Vec3, z));
	r |= engine->RegisterGlobalFunction("Vec3 MakeVec(float, float, float)", asFUNCTION(MakeVec),
	                                    asCALL_CDECL);
	r |= engine->RegisterGlobalFunction("float SumVal(Vec3)", asFUNCTION(SumVal), asCALL_CDECL);
	r |= engine->RegisterObjectType(
	  "Counter", sizeof(Counter),
	  asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLINTS);
	r |= engine->RegisterObjectProperty("Counter", "int value", asOFFSET(Counter, value));
	r |= engine->RegisterObjectMethod("Counter", "int Add(int)", asMETHOD(Counter, Add),
	                                  asCALL_THISCALL);
	r |= engine->RegisterGlobalFunction("string Shout(const string &in)", asFUNCTION(Shout),
	                                    asCALL_CDECL);
	r |= engine->RegisterObjectType("Shape", 0, asOBJ_REF | asOBJ_NOCOUNT);
	r |= engine->RegisterObjectMethod("Shape", "int Id()", asMETHOD(Shape, Id), asCALL_THISCALL);
	r |= engine->RegisterGlobalFunction("Shape@ CirclePtr()", asFUNCTION(CirclePtr), asCALL_CDECL);
	r |= engine->RegisterObjectType("Font", 0, asOBJ_REF);
	r |= engine->RegisterObjectBehaviour("Font", asBEHAVE_FACTORY, "Font@ f()", asFUNCTION(FontFactory),
	                                    asCALL_CDECL);
	r |= engine->RegisterObjectBehaviour("Font", asBEHAVE_ADDREF, "void f()", asMETHOD(Font, AddRef),
	                                    asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("Font", asBEHAVE_RELEASE, "void f()", asMETHOD(Font, Release),
	                                    asCALL_THISCALL);
	r |= engine->RegisterGlobalFunction("void ForceGC()", asFUNCTION(ForceGC), asCALL_CDECL);
	r |= engine->RegisterGlobalFunction("int FontLive()", asFUNCTION(FontLive), asCALL_CDECL);
	g_engine = engine;
	if (r < 0) {
		Fail("registration");
		engine->ShutDownAndRelease();
		return 1;
	}

	int status = RunScript(engine);
	engine->ShutDownAndRelease();
	if (g_failures)
		std::fprintf(stderr, "%d failure(s)\n", g_failures);
	else
		std::printf("AngelScript smoke test passed\n");
	return status || g_failures ? 1 : 0;
}
