// Logo 3D Extrude - FFGL effect for Resolume Arena
// Replaces source/plugins/AddSubtract/AddSubtract.cpp in github.com/resolume/ffgl
#include <FFGLSDK.h>
#include <chrono>
#include <cmath>
using namespace ffglex;

enum { P_DEPTH, P_ROTY, P_SPIN, P_ROTX, P_SIZE, P_SHINE, P_HUE, P_COLOR, P_SWEEPSPEED, P_SWEEP, P_COUNT };

static const char vsCode[] = R"(#version 410 core
layout(location = 0) in vec4 vPosition;
layout(location = 1) in vec2 vUV;
out vec2 uv;
void main() { gl_Position = vPosition; uv = vUV; }
)";

static const char fsCode[] = R"(#version 410 core
uniform sampler2D tex;
uniform vec2 MaxUV;
uniform float Aspect, Depth, AngY, AngX, Size, Shine, Hue, ColorMix, SweepPos, Sweep;
in vec2 uv;
out vec4 fragColor;

vec4 logo(vec2 p) {
	vec2 t = p / vec2(Aspect, 1.0) * 0.5 + 0.5;
	if (any(lessThan(t, vec2(0.0))) || any(greaterThan(t, vec2(1.0)))) return vec4(0.0);
	return textureLod(tex, t * MaxUV, 0.0);
}

void main() {
	float cy = cos(AngY), sy = sin(AngY), cx = cos(AngX), sx = sin(AngX);
	mat3 R = mat3(cy, 0, -sy,  0, 1, 0,  sy, 0, cy) * mat3(1, 0, 0,  0, cx, sx,  0, -sx, cx);
	mat3 inv = transpose(R);

	vec2 s = (uv * 2.0 - 1.0) * vec2(Aspect, 1.0) / Size;
	vec3 ro = inv * vec3(0.0, 0.0, 5.0);
	vec3 rd = inv * normalize(vec3(s, -5.0));

	vec3 box = vec3(Aspect, 1.0, Depth);
	vec3 a = (-box - ro) / rd, b = (box - ro) / rd;
	vec3 lo = min(a, b), hi = max(a, b);
	float t0 = max(max(lo.x, lo.y), lo.z);
	float t1 = min(min(hi.x, hi.y), hi.z);
	fragColor = vec4(0.0);
	if (t1 <= t0) return;

	const int N = 320;
	float dt = (t1 - t0) / float(N);
	for (int i = 0; i < N; i++) {
		vec3 p = ro + rd * (t0 + dt * (float(i) + 0.5));
		vec4 c = logo(p.xy);
		if (c.a < 0.5) continue;

		vec3 base = c.rgb / c.a;
		vec3 n = vec3(0.0, 0.0, sign(p.z));
		bool side = abs(p.z) < Depth - max(dt, 0.004);
		if (side) {
			float e = 0.008;
			vec2 g = vec2(logo(p.xy - vec2(e, 0)).a - logo(p.xy + vec2(e, 0)).a,
			              logo(p.xy - vec2(0, e)).a - logo(p.xy + vec2(0, e)).a);
			n = vec3(g / max(length(g), 0.0001), 0.0);
		}
		vec3 wn = R * n;
		vec3 ref = reflect(normalize(vec3(s, -5.0)), wn);
		float diff = 0.35 + 0.65 * max(dot(wn, normalize(vec3(0.4, 0.6, 0.7))), 0.0);
		float chrome = smoothstep(0.2, 0.9, sin(ref.x * 6.0 + ref.y * 4.0 + p.y * 2.0) * 0.5 + 0.5);
		vec3 col = base * (side ? diff * 0.7 : 0.6 + 0.4 * diff);
		col += Shine * chrome * (side ? 0.8 : 0.45);
		// colour change
		vec3 tint = clamp(abs(fract(Hue + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
		float lum = dot(col, vec3(0.299, 0.587, 0.114));
		col = mix(col, tint * (0.25 + lum), ColorMix);

		// white light sweeping diagonally, left to right
		float d = uv.x + (uv.y - 0.5) * 0.35 - (SweepPos * 2.0 - 0.5);
		col += Sweep * exp(-d * d / 0.004);

		fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
		return;
	}
}
)";

class Logo3D : public CFFGLPlugin
{
public:
	Logo3D()
	{
		SetMinInputs( 1 );
		SetMaxInputs( 1 );
		const char* names[ P_COUNT ] = { "Depth", "Rotate Y", "Spin Speed", "Rotate X", "Size", "Shine",
			"Color Hue", "Color Amount", "Sweep Speed", "Sweep Light" };
		for( unsigned int i = 0; i < P_COUNT; ++i )
			SetParamInfo( i, names[ i ], FF_TYPE_STANDARD, v[ i ] );
	}

	FFResult InitGL( const FFGLViewportStruct* vp ) override
	{
		if( !shader.Compile( vsCode, fsCode ) || !quad.Initialise() )
		{
			DeInitGL();
			return FF_FAIL;
		}
		last = std::chrono::steady_clock::now();
		return CFFGLPlugin::InitGL( vp );
	}

	FFResult ProcessOpenGL( ProcessOpenGLStruct* pGL ) override
	{
		if( pGL->numInputTextures < 1 || pGL->inputTextures[ 0 ] == nullptr )
			return FF_FAIL;
		const FFGLTextureStruct& in = *pGL->inputTextures[ 0 ];

		auto now = std::chrono::steady_clock::now();
		float delta = std::chrono::duration< float >( now - last ).count();
		last = now;
		spin = std::fmod( spin + delta * ( v[ P_SPIN ] - 0.5f ) * 6.2832f, 6.2832f );

		// speed: 0 = stopped, 1 = 2 sweeps per second
		sweep = std::fmod( sweep + delta * v[ P_SWEEPSPEED ] * 2.0f, 1.0f );

		ScopedShaderBinding shaderBinding( shader.GetGLID() );
		ScopedSamplerActivation sampler( 0 );
		Scoped2DTextureBinding texture( in.Handle );
		FFGLTexCoords uvMax = GetMaxGLTexCoords( in );

		shader.Set( "tex", 0 );
		shader.Set( "MaxUV", uvMax.s, uvMax.t );
		shader.Set( "Aspect", float( in.Width ) / float( in.Height ) );
		shader.Set( "Depth", 0.01f + v[ P_DEPTH ] * 0.8f );
		shader.Set( "AngY", ( v[ P_ROTY ] - 0.5f ) * 6.2832f + spin );
		shader.Set( "AngX", ( v[ P_ROTX ] - 0.5f ) * 3.1416f );
		shader.Set( "Size", 0.2f + v[ P_SIZE ] * 1.2f );
		shader.Set( "Shine", v[ P_SHINE ] );
		shader.Set( "Hue", v[ P_HUE ] );
		shader.Set( "ColorMix", v[ P_COLOR ] );
		shader.Set( "SweepPos", sweep );
		shader.Set( "Sweep", v[ P_SWEEP ] );
		quad.Draw();
		return FF_SUCCESS;
	}

	FFResult DeInitGL() override
	{
		shader.FreeGLResources();
		quad.Release();
		return FF_SUCCESS;
	}

	FFResult SetFloatParameter( unsigned int index, float value ) override
	{
		if( index >= P_COUNT )
			return FF_FAIL;
		v[ index ] = value;
		return FF_SUCCESS;
	}

	float GetFloatParameter( unsigned int index ) override
	{
		return index < P_COUNT ? v[ index ] : 0.0f;
	}

private:
	// Depth, RotY, Spin, RotX, Size, Shine, Hue, Color, SweepSpeed, Sweep
	float v[ P_COUNT ] = { 0.3f, 0.58f, 0.5f, 0.5f, 0.5f, 0.5f, 0.6f, 0.0f, 0.25f, 0.8f };
	float spin = 0.0f;
	float sweep = 0.0f;
	std::chrono::steady_clock::time_point last;
	FFGLShader shader;
	FFGLScreenQuad quad;
};

static CFFGLPluginInfo PluginInfo(
	PluginFactory< Logo3D >,
	"LG3D", "Logo 3D Extrude",
	2, 1, 1, 0, FF_EFFECT,
	"Extrude a transparent logo into a rotating 3D object",
	"Logo 3D" );
