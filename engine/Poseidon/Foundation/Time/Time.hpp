#pragma once

#include <Poseidon/Foundation/platform.hpp>
#include <Poseidon/Foundation/Common/FltOpts.hpp>

#include <algorithm>
#include <cstdint>
namespace Poseidon::Foundation
{
class AbstractTime
{
protected:
	int _time;	// time in milliseconds
public:
	__forceinline AbstractTime() {_time = 0;}
	__forceinline AbstractTime(int time) {_time = time;}

	__forceinline int toInt() const {return _time;}
	__forceinline float toFloat() const {return 1e-3f * _time;}
	__forceinline int MsFrac() const
	{ // millisecond fraction
		return _time%1000;
	}
protected:
	float Diff( const AbstractTime &x ) const;
};

#define UITimeVal const UITime &

class UITime : public AbstractTime
{
public:
	__forceinline UITime() : AbstractTime() {}
	__forceinline explicit UITime(int time) : AbstractTime(time) {}
	__forceinline UITime(UITimeVal src) {_time = src._time;}

#ifdef NDEBUG
	__forceinline  void operator +=(float diff);
	__forceinline  void operator -=(float diff);
	__forceinline  float operator -(UITimeVal src) const;
	__forceinline  UITime operator -(float diff) const;
	__forceinline  UITime operator +(float diff) const;
#else
	void operator +=(float diff);
	void operator -=(float diff);
	float operator -(UITimeVal src) const;
	UITime operator -(float diff) const;
	UITime operator +(float diff) const;
#endif

	__forceinline void operator =(UITimeVal src) {_time = src._time;}
	__forceinline bool operator ==(UITimeVal arg) const {return _time == arg._time;}
	__forceinline bool operator !=(UITimeVal arg) const {return _time != arg._time;}
	__forceinline bool operator <(UITimeVal arg) const {return _time < arg._time;}
	__forceinline bool operator >(UITimeVal arg) const {return _time > arg._time;}
	__forceinline bool operator <=(UITimeVal arg) const {return _time <= arg._time;}
	__forceinline bool operator >=(UITimeVal arg) const {return _time >= arg._time;}

	__forceinline float Diff(UITimeVal x ) const {return AbstractTime::Diff(x);}
};

#define TimeVal const Time &

// in-game time (full, millisecond resolution)
class Time
{
    int64_t _time = 0;

    static int64_t SecondsToMilliseconds(double seconds)
    {
        const double ms = std::nearbyint(seconds * 1000.0);
        return std::isnan(ms) ? 0 : static_cast<int64_t>(std::clamp(ms, -double(Limit), double(Limit)));
    }

public:
    static constexpr int64_t Limit = int64_t{1} << 52;

    Time() = default;
    explicit Time(int64_t ms) : _time(std::clamp(ms, -Limit, Limit)) {}

    int64_t toInt() const { return _time; }
    float toFloat() const { return Diff(Time(0)); }
    int MsFrac() const { return static_cast<int>(_time % 1000); }

    Time Floor() const { return Time(_time - MsFrac()); }
    Time AddMs(int ms) const { return Time(_time + ms); }

    void operator+=(float diff) { *this = *this + diff; }
    void operator-=(float diff) { *this = *this - diff; }
    float operator-(TimeVal src) const { return Diff(src); }
    Time operator-(float diff) const { return Time(_time - SecondsToMilliseconds(diff)); }
    Time operator+(float diff) const { return Time(_time + SecondsToMilliseconds(diff)); }
    bool operator==(TimeVal src) const { return _time == src._time; }
    bool operator!=(TimeVal src) const { return _time != src._time; }
    bool operator<(TimeVal src) const { return _time < src._time; }
    bool operator>(TimeVal src) const { return _time > src._time; }
    bool operator<=(TimeVal src) const { return _time <= src._time; }
    bool operator>=(TimeVal src) const { return _time >= src._time; }

    float Diff(TimeVal src) const { return static_cast<float>(1e-3 * (_time - src._time)); }
};

#define UITIME_MAX ::Poseidon::Foundation::UITime(INT_MAX)
#define UITIME_MIN ::Poseidon::Foundation::UITime(-INT_MAX)
#define TIME_MAX ::Poseidon::Foundation::Time(::Poseidon::Foundation::Time::Limit)
#define TIME_MIN ::Poseidon::Foundation::Time(-::Poseidon::Foundation::Time::Limit)

#ifdef NDEBUG

__forceinline  void UITime::operator +=(float diff) {_time += ::toLargeInt(1e3f * diff);}
__forceinline  void UITime::operator -=(float diff) {_time -= ::toLargeInt(1e3f * diff);}
__forceinline  float UITime::operator -(UITimeVal src) const {return 1e-3f * (_time - src._time);}
__forceinline  UITime UITime::operator -(float diff) const {UITime ret = *this; ret -= diff; return ret;}
__forceinline  UITime UITime::operator +(float diff) const {UITime ret = *this; ret += diff; return ret;}

#endif


#define TIMESEC_MAX ::Poseidon::Foundation::TimeSec(SHRT_MAX)
#define TIMESEC_MIN ::Poseidon::Foundation::TimeSec(-SHRT_MAX)

// in-game time (compact, second resolution)
class TimeSec 
{
	short _time;

	public:
	__forceinline explicit TimeSec(short time) {_time=time;}
	explicit TimeSec(Time time)
	{
        _time = static_cast<short>(std::clamp(time.toInt() / 1000, -int64_t{SHRT_MAX}, int64_t{SHRT_MAX}));
	}
	operator Time() const {return Time(_time*1000);}

	__forceinline void operator =(TimeSec src) {_time = src._time;}
	__forceinline bool operator ==(TimeSec arg) const {return _time == arg._time;}
	__forceinline bool operator !=(TimeSec arg) const {return _time != arg._time;}
	__forceinline bool operator <(TimeSec arg) const {return _time < arg._time;}
	__forceinline bool operator >(TimeSec arg) const {return _time > arg._time;}
	__forceinline bool operator <=(TimeSec arg) const {return _time <= arg._time;}
	__forceinline bool operator >=(TimeSec arg) const {return _time >= arg._time;}
};


} // namespace Poseidon::Foundation
