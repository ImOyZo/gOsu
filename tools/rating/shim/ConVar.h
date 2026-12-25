#ifndef RATING_SHIM_CONVAR_H
#define RATING_SHIM_CONVAR_H

enum { FCVAR_NONE = 0 };

// constant value only
class ConVar
{
public:
	ConVar(const char *, float value, int = 0, const char * = "") : m_fValue(value) {}

	float getFloat() const {return m_fValue;}
	int getInt() const {return (int)m_fValue;}
	bool getBool() const {return m_fValue > 0.0f;}

private:
	float m_fValue;
};

#endif
