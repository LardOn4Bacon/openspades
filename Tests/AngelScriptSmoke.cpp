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

// Native ref type whose GC behaviours are virtual, including GetRefCount.
// A script class holds it. Several full GC cycles must leave it alive with
// the script's reference still counted. This is the path that destroyed the
// renderer's last reference on the device.
struct Side {
	virtual int SideId() { return 1; }
	virtual ~Side() {}
};
struct GcNative : Side {
	static int live;
	static GcNative *pinned;
	int refs;
	bool flag;
	GcNative *other;

	GcNative() : refs(1), flag(false), other(nullptr) { ++live; }
	~GcNative() override {
		--live;
		if (pinned == this)
			pinned = nullptr;
	}
	virtual void AddRef() {
		flag = false;
		++refs;
	}
	virtual void Release() {
		flag = false;
		if (--refs == 0)
			delete this;
	}
	virtual int GetRefCount() { return refs; }
	virtual void SetFlag() { flag = true; }
	virtual bool GetFlag() { return flag; }
	virtual void EnumRefs(asIScriptEngine *engine) {
		if (other)
			engine->GCEnumCallback(other);
	}
	virtual void ReleaseRefs(asIScriptEngine *) {
		GcNative *held = other;
		other = nullptr;
		if (held)
			held->Release();
	}
	void SetOther(GcNative *node) {
		if (node)
			node->AddRef();
		GcNative *old = other;
		other = node;
		if (old)
			old->Release();
	}
};

int GcNative::live = 0;
GcNative *GcNative::pinned = nullptr;

// Matches GLRenderer: non-virtual AddRef/Release on a type with a vtable
// and a second base. The script stores a handle. GC must not drop it.
struct MapListen {
	virtual void OnMap() {}
	virtual ~MapListen() {}
};
struct Device : MapListen {
	static int destroyed;
	static Device *kept;
	int refs;
	Device() : refs(1) {}
	~Device() override {
		++destroyed;
		if (kept == this)
			kept = nullptr;
	}
	void AddRef() { ++refs; }
	void Release() {
		if (--refs == 0)
			delete this;
	}
	int GetRefCount() { return refs; }
};

int Device::destroyed = 0;
Device *Device::kept = nullptr;

asIScriptEngine *g_engine = nullptr;

GcNative *GcNativeFactory() {
	GcNative *node = new GcNative();
	asITypeInfo *type = g_engine->GetTypeInfoByName("GcNative");
	if (type)
		g_engine->NotifyGarbageCollectorOfNewObject(node, type);
	return node;
}

GcNative *PinNative() {
	GcNative *node = GcNativeFactory();
	node->AddRef();
	GcNative::pinned = node;
	return node;
}

int PinnedRefs() { return GcNative::pinned ? GcNative::pinned->refs : -1; }
int PinnedLive() { return GcNative::live; }

Device *DeviceFactory() {
	Device *device = new Device();
	Device::kept = device;
	return device;
}

int DeviceRefs() { return Device::kept ? Device::kept->refs : -1; }
int DeviceDestroyed() { return Device::destroyed; }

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

            // Virtual GetRefCount/AddRef/Release on a native GC object that a
            // script class still holds. Full cycles must not collect it, and
            // the script handle plus the C++ pin must both be visible.
            GcNative@ pinned = PinNative();
            Bag@ bag = Bag();
            @bag.item = pinned;
            int before = PinnedRefs();
            if (before < 2)
                return 30;
            ForceGC();
            ForceGC();
            if (pinned is null || bag.item is null)
                return 31;
            if (pinned.GetRefCount() != PinnedRefs())
                return 32;
            if (PinnedRefs() < before)
                return 33;
            if (PinnedLive() < 1)
                return 34;

            // Non-virtual AddRef, second base, not a GC type. Same shape as
            // the renderer. The script handle must keep it alive.
            Device@ device = Device();
            @bag.device = device;
            int deviceBefore = DeviceRefs();
            if (deviceBefore < 2)
                return 40;
            ForceGC();
            if (bag.device is null)
                return 41;
            if (DeviceRefs() < deviceBefore || DeviceDestroyed() != 0)
                return 42;

            // Leave a global handle so C++ can collect after Main returns
            // without the local variables still protecting the object.
            @g_hold = pinned;
            return 0;
        }
        GcNative@ g_hold;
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
        class Bag {
            GcNative@ item;
            Device@ device;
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
	// Main stored the native object in a global. Collect from C++ the same
	// way the console does after AddLine: several full cycles, object still held.
	for (int i = 0; i < 6; ++i)
		engine->GarbageCollect(asGC_FULL_CYCLE | asGC_DETECT_GARBAGE | asGC_DESTROY_GARBAGE);
	int settled = PinnedRefs();
	for (int i = 0; i < 6; ++i)
		engine->GarbageCollect(asGC_FULL_CYCLE | asGC_DETECT_GARBAGE | asGC_DESTROY_GARBAGE);
	// The C++ pin and the script global are two real references. Further
	// cycles must not keep releasing the object.
	if (!GcNative::pinned || settled < 2 || PinnedRefs() != settled) {
		std::fprintf(stderr, "pinned refs settled %d then %d live %d\n", settled, PinnedRefs(),
		             GcNative::live);
		Fail("full GC dropped a native object a script handle still owns");
	}
	ctx->Release();
	ctx = nullptr;
	// Locals are gone. The global handle still owns one font. The cycle
	// must be collected, and that collection must not take the live font.
	ForceGC();
	if (Font::live != 1) {
		std::fprintf(stderr, "fonts still live after GC: %d\n", Font::live);
		Fail("GC collected a live font or kept a dead cycle");
	}
	if (GcNative::pinned) {
		GcNative *node = GcNative::pinned;
		GcNative::pinned = nullptr;
		node->Release();
	}
	if (Device::kept) {
		Device *device = Device::kept;
		Device::kept = nullptr;
		device->Release();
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
	r |= engine->RegisterObjectType("GcNative", 0, asOBJ_REF | asOBJ_GC);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_FACTORY, "GcNative@ f()",
	                                    asFUNCTION(GcNativeFactory), asCALL_CDECL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_ADDREF, "void f()",
	                                    asMETHOD(GcNative, AddRef), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_RELEASE, "void f()",
	                                    asMETHOD(GcNative, Release), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_GETREFCOUNT, "int f()",
	                                    asMETHOD(GcNative, GetRefCount), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_SETGCFLAG, "void f()",
	                                    asMETHOD(GcNative, SetFlag), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_GETGCFLAG, "bool f()",
	                                    asMETHOD(GcNative, GetFlag), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_ENUMREFS, "void f(int&in)",
	                                    asMETHOD(GcNative, EnumRefs), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("GcNative", asBEHAVE_RELEASEREFS, "void f(int&in)",
	                                    asMETHOD(GcNative, ReleaseRefs), asCALL_THISCALL);
	r |= engine->RegisterObjectMethod("GcNative", "int GetRefCount()",
	                                  asMETHOD(GcNative, GetRefCount), asCALL_THISCALL);
	r |= engine->RegisterGlobalFunction("GcNative@ PinNative()", asFUNCTION(PinNative), asCALL_CDECL);
	r |= engine->RegisterGlobalFunction("int PinnedRefs()", asFUNCTION(PinnedRefs), asCALL_CDECL);
	r |= engine->RegisterGlobalFunction("int PinnedLive()", asFUNCTION(PinnedLive), asCALL_CDECL);
	r |= engine->RegisterObjectType("Device", 0, asOBJ_REF);
	r |= engine->RegisterObjectBehaviour("Device", asBEHAVE_FACTORY, "Device@ f()",
	                                    asFUNCTION(DeviceFactory), asCALL_CDECL);
	r |= engine->RegisterObjectBehaviour("Device", asBEHAVE_ADDREF, "void f()",
	                                    asMETHOD(Device, AddRef), asCALL_THISCALL);
	r |= engine->RegisterObjectBehaviour("Device", asBEHAVE_RELEASE, "void f()",
	                                    asMETHOD(Device, Release), asCALL_THISCALL);
	r |= engine->RegisterObjectMethod("Device", "int GetRefCount()", asMETHOD(Device, GetRefCount),
	                                  asCALL_THISCALL);
	r |= engine->RegisterGlobalFunction("int DeviceRefs()", asFUNCTION(DeviceRefs), asCALL_CDECL);
	r |= engine->RegisterGlobalFunction("int DeviceDestroyed()", asFUNCTION(DeviceDestroyed),
	                                    asCALL_CDECL);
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
