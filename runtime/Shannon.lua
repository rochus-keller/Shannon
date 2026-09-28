--[[
* Copyright 2025, 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
* This file is part of the Shannon algorithmic composition environment.
*
* The following is the license that applies to this copy of the
* application. For a license to use the application under conditions
* other than those described here, please email to me@rochus-keller.ch.
*
* GNU General Public License Usage
* This file may be used under the terms of the GNU General Public
* License (GPL) versions 2.0 or 3.0 as published by the Free Software
* Foundation and appearing in the file LICENSE.GPL included in
* the packaging of this file. Please review the following information
* to ensure GNU General Public Licensing requirements will be met:
* http://www.fsf.org/licensing/licenses/info/gplv2.html and
* http://www.gnu.org/copyleft/gpl.html.
]]--

local ffi = require("ffi")
local floor = math.floor
local S = {}

ffi.cdef[[ typedef void (*shn_emit_t)(int, int, int, int, int, int); ]]
local cemit = ffi.cast("shn_emit_t", SHN_EMIT)
ffi.cdef[[ typedef int (*shn_rate_t)(void); ]]
local crate = SHN_RATE and ffi.cast("shn_rate_t", SHN_RATE)
ffi.cdef[[ typedef void (*shn_voice_t)(int, int, const char*, const char*, const char*, const char*); ]]
local cvoice = SHN_VOICE and ffi.cast("shn_voice_t", SHN_VOICE)
ffi.cdef[[ typedef int (*shn_resolve_t)(const char*, const char*, int, int*, int*, char*, int, char*, int); ]]
local cresolve = SHN_RESOLVE and ffi.cast("shn_resolve_t", SHN_RESOLVE)

local NOTEOFF, NOTEON, CONTROL, PROGRAM, BEND, TEMPO = 0x80, 0x90, 0xb0, 0xc0, 0xe0, 0x100

S.PPQ = 480
S.W, S.H, S.Q, S.E, S.S, S.T = 1920, 960, 480, 240, 120, 60
S.now = 0
S.bpm = 120
S.params = SHN_PARAMS or {}

-- entries: { t, k (0 = note off, 1 = wake), s (sequence), ... }
local heap, hn, seqc = {}, 0, 0

local function less(a, b)
   if a.t ~= b.t then return a.t < b.t end
   if a.k ~= b.k then return a.k < b.k end
   return a.s < b.s
end

local function hpush(e)
   seqc = seqc + 1
   e.s = seqc
   hn = hn + 1
   local i = hn
   while i > 1 do
      local p = floor(i / 2)
      if less(e, heap[p]) then heap[i] = heap[p]; i = p else break end
   end
   heap[i] = e
end

local function hpop()
   local top = heap[1]
   local last = heap[hn]
   heap[hn] = nil
   hn = hn - 1
   if hn > 0 then
      local i = 1
      while true do
         local l = 2 * i
         if l > hn then break end
         local r = l + 1
         local c = ( r <= hn and less(heap[r], heap[l]) ) and r or l
         if less(heap[c], last) then heap[i] = heap[c]; i = c else break end
      end
      heap[i] = last
   end
   return top
end

-- Park-Miller minimal standard
local function rnext(p)
   p.seed = ( p.seed * 16807 ) % 2147483647
   return p.seed
end

local function hnext(p)
   p.hseed = ( p.hseed * 16807 ) % 2147483647
   return ( p.hseed - 1 ) / 2147483646
end

local function lnext(p)
   p.lseed = ( p.lseed * 16807 ) % 2147483647
   return ( p.lseed - 1 ) / 2147483646
end

local function tnext(p)
   p.tseed = ( p.tseed * 16807 ) % 2147483647
   return ( p.tseed - 1 ) / 2147483646
end

local function mkseed(a, b)
   local s = ( a * 31 + b * 7919 + 12345 ) % 2147483647
   if s <= 0 then s = s + 2147483646 end
   return s
end

local current = nil
local nlive = 0
local npending = 0 -- pending note-ons and note-offs in the heap
local tracestart
local traceend
local traceDelayedNote
local keyoff
local function rootseed(a)
   local s = ( a * 31 + 12345 ) % 2147483647
   if s == 0 then s = 12314 end
   return s
end
local rootSeed = rootseed(SHN_SEED or 1)
local root = { env = { part = false, transpose = 0, vel = 0, loud = 0, stretch = 1, gate = 1,
                       vnoise = 0, tnoise = 0, lnoise = 0, restrike = 30 },
               seed = rootSeed, hseed = mkseed(rootSeed, 7919), lseed = mkseed(rootSeed, 7927),
               tseed = mkseed(rootSeed, 7933),
               nspawn = 0, kids = {}, offs = {}, name = "root" }

local function newproc(f, parent, env, args, nargs, tag)
   local penv = parent.env
   local e = setmetatable(env or {}, { __index = penv })
   parent.nspawn = parent.nspawn + 1
   parent.nkids = ( parent.nkids or 0 ) + 1
   local seed = mkseed(parent.seed, parent.nspawn)
   local p = { env = e, parent = parent, kids = {}, offs = {}, nspawn = 0, nkids = 0,
               seed = seed, hseed = mkseed(seed, 7919), lseed = mkseed(seed, 7927),
               tseed = mkseed(seed, 7933) }
   for i = 1, 3 do rnext(p) end
   p.co = coroutine.create(function() return f(unpack(args, 1, nargs)) end)
   local kids = parent.kids
   kids[#kids + 1] = p
   if #kids > 64 then
      local j = 0
      for i = 1, #kids do
         if not kids[i].dead then j = j + 1; kids[j] = kids[i] end
      end
      for i = j + 1, #kids do kids[i] = nil end
   end
   nlive = nlive + 1
   if tracestart then tracestart(p, f, parent, args, nargs, tag) end
   return p
end

local function schedule(p, t)
   local e = { t = t, k = 1, p = p }
   p.wake = e
   hpush(e)
end

local function block()
   local p = current
   p.blocked = true
   return coroutine.yield()
end

local function wakeup(p, v)
   if p.dead or not p.blocked then return end
   p.blocked = false
   p.rv = v
   schedule(p, S.now)
end

local function release(p)
   local offs = p.offs
   for i = 1, #offs do
      local e = offs[i]
      if not e.done then
         e.done = true
         npending = npending - 1
         if e.k ~= 3 then keyoff(e) end
      end
   end
   p.offs = {}
end

local function finish(p)
   if p.dead then return end
   if traceend then traceend(p) end
   p.dead = true
   p.wake = nil
   nlive = nlive - 1
   local f = p.onexit
   p.onexit = nil
   if f then f(p) end
   -- a process terminates when its body is done and all its children have terminated
   local q = p.parent
   if q then
      q.nkids = q.nkids - 1
      if q.bodydone and q.nkids == 0 then finish(q) end
   end
end

local function bodydone(p)
   p.bodydone = true
   if p.nkids == 0 then finish(p) end
end

function S.kill(p)
   if p == nil or p.dead then return end
   p.bodydone = true
   local kids = p.kids
   for i = 1, #kids do S.kill(kids[i]) end
   release(p)
   finish(p)
end

local function selfcheck()
   if current and current.dead then
      while true do coroutine.yield() end
   end
end

function S.current() return current end

function S.start(f, ...)
   local parent = current or root
   local p = newproc(f, parent, nil, { ... }, select("#", ...))
   schedule(p, S.now)
   return p
end

local function rawwait(d)
   d = floor(d + 0.5)
   if d < 0 then error("negative wait", 3) end
   schedule(current, S.now + d)
   coroutine.yield()
end

function S.wait(d)
   rawwait(d * current.env.stretch)
end

function S.waituntil(t)
   if t > S.now then rawwait(t - S.now) end
end

-- run all fs concurrently; return when all are done, or when the first is done if opt.first,
-- or when opt.untilsig is emitted; the remaining branches are aborted.
function S.par(fs, opt)
   local me = current
   local n = #fs
   if n == 0 then return end
   local kids, left, closed = {}, n, false
   local first = opt and opt.first
   local sub
   local function close()
      if closed then return end
      closed = true
      if sub then sub.dead = true end
      for i = 1, #kids do S.kill(kids[i]) end
      wakeup(me)
   end
   for i = 1, n do
      local f = fs[i]
      local env = opt and opt.envs and opt.envs[i]
      local k = newproc(f, me, env, {}, 0, i)
      k.onexit = function()
         left = left - 1
         if first or left == 0 then close() end
      end
      kids[i] = k
      schedule(k, S.now)
   end
   if opt and opt.untilsig then
      sub = S.subscribe(opt.untilsig, close)
   end
   if opt and opt.dur then
      local d = opt.dur
      local k = newproc(function() S.wait(d) end, me, nil, {}, 0, 0)
      k.onexit = close
      kids[#kids + 1] = k
      schedule(k, S.now)
   end
   block()
   closed = true
   if sub then sub.dead = true end
end

function S.during(d, f)
   d = floor(d + 0.5)
   local span = { S.now, d }
   S.par({ f, function() S.wait(d) end }, { first = true, envs = { { span = span }, {} } })
end

function S.progress()
   -- position of now in the innermost during block, 0..1
   local sp = current.env.span
   if sp == nil then error("progress outside of a during block", 2) end
   local x = ( S.now - sp[1] ) / sp[2]
   if x < 0 then return 0 elseif x > 1 then return 1 end
   return x
end

function S.pct(x)
   -- fraction of the innermost during block in ticks
   local sp = current.env.span
   if sp == nil then error("percentage outside of a during block", 2) end
   return floor(sp[2] * x / 100 + 0.5)
end

function S.spanend()
   local sp = current.env.span
   return sp[1] + sp[2]
end

function S.signal(name) return { name = name, subs = {} } end

function S.subscribe(sig, f)
   local sub = { f = f }
   sig.subs[#sig.subs + 1] = sub
   return sub
end

function S.emit(sig, v)
   local subs = sig.subs
   sig.subs = {}
   for i = 1, #subs do
      local s = subs[i]
      if not s.dead then s.dead = true; s.f(v) end
   end
   selfcheck()
end

function S.await(sig)
   local me = current
   S.subscribe(sig, function(v) wakeup(me, v) end)
   return block()
end

function S.with(t, f, ...)
   local p = current
   local old = p.env
   p.env = setmetatable(t, { __index = old })
   local ok, err = pcall(f, ...)
   p.env = old
   if not ok then error(err, 0) end
end

function S.env(k) return current.env[k] end

function S.rand(lo, hi)
   local p = current or root
   return lo + rnext(p) % ( hi - lo + 1 )
end

function S.randf(lo, hi)
   local p = current or root
   return lo + ( hi - lo ) * ( rnext(p) / 2147483647 )
end

function S.chance(x)
   return S.randf(0, 1) < x
end

function S.pick(t)
   return t[S.rand(1, #t)]
end

function S.sec(x) return floor(x * S.bpm / 60 * S.PPQ + 0.5) end
function S.bars(n) return floor(n * S.W + 0.5) end

local owner = {}

local function emit(type, ch, d1, d2, val)
   cemit(type, S.now, ch, d1, d2, val or 0)
end

keyoff = function(e)
   local i = e.ch * 128 + e.key
   if owner[i] == e then
      owner[i] = nil
      emit(NOTEOFF, e.ch, e.key, 0)
   end
end

local function fold(key, reg)
   local lo, hi = reg[1], reg[2]
   while key > hi do key = key - 12 end
   while key < lo do key = key + 12 end
   return key
end

local function sound(p, ch, key, vel, len, rs)
   local i = ch * 128 + key
   local o = owner[i]
   if o then
      if S.now - o.on < rs then return false end
      emit(NOTEOFF, ch, key, 0)
      o.done = true
      npending = npending - 1
   end
   emit(NOTEON, ch, key, vel)
   local e = { t = S.now + len, k = 0, ch = ch, key = key, on = S.now }
   hpush(e)
   npending = npending + 1
   owner[i] = e
   local offs = p.offs
   offs[#offs + 1] = e
   if #offs > 64 then
      local j = 0
      for k = 1, #offs do
         if not offs[k].done then j = j + 1; offs[j] = offs[k] end
      end
      for k = j + 1, #offs do offs[k] = nil end
   end
   return true
end

function S.note(key, vel, len, ch)
   local p = current
   local env = p.env
   ch = ch or S.chanof(env.part)
   key = key + env.transpose
   if env.register then key = fold(key, env.register) end
   if key < 0 then key = 0 elseif key > 127 then key = 127 end
   vel = floor(vel + env.vel + env.loud + 0.5)
   local vnoise = env.vnoise or 0
   if vnoise ~= 0 then
      vel = vel + floor(vel * vnoise * ( hnext(p) + hnext(p) - 1 ) + 0.5)
   end
   if vel < 1 then vel = 1 elseif vel > 127 then vel = 127 end
   len = floor(len * env.stretch * env.gate + 0.5)
   local lnoise = env.lnoise or 0
   if lnoise > 0 then
      len = len + S.sec(lnoise * 0.0005 * ( lnext(p) + lnext(p) ))
   end
   if len < 1 then len = 1 end
   local tnoise = env.tnoise or 0
   local d = 0
   if tnoise > 0 then
      d = S.sec(tnoise * 0.0005 * ( tnext(p) + tnext(p) ))
   end
   local restrike = env.restrike or 30
   local rs = 0
   if restrike > 0 then rs = S.sec(restrike * 0.001) end
   if d == 0 then
      if not sound(p, ch, key, vel, len, rs) then d = -1 end
   else
      local e = { t = S.now + d, k = 3, p = p, ch = ch, key = key, vel = vel, len = len, rs = rs }
      hpush(e)
      npending = npending + 1
      local offs = p.offs
      offs[#offs + 1] = e
      if traceDelayedNote then traceDelayedNote(e, p, ch, key, vel, len) end
      if #offs > 64 then
         local j = 0
         for k = 1, #offs do
            if not offs[k].done then j = j + 1; offs[j] = offs[k] end
         end
         for k = j + 1, #offs do offs[k] = nil end
      end
   end
   return key, vel, len, d
end

function S.cc(num, val, ch)
   emit(CONTROL, ch or S.chanof(current.env.part), num, val)
end

function S.program(prog, ch, bank)
   if not ch then
      local v = S.voiceof(current.env.part)
      v.patch = prog
      if bank then v.bank = bank end
      ch = S.chanof(v)
   end
   if bank then emit(CONTROL, ch, 0, bank) end
   emit(PROGRAM, ch, prog, 0)
end

function S.bend(val, ch)
   emit(BEND, ch or S.chanof(current.env.part), 0, 0, val)
end

S.GM = {
   "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano",
   "Electric Piano 1", "Electric Piano 2", "Harpsichord", "Clavinet",
   "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
   "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
   "Acoustic Guitar (nylon)", "Acoustic Guitar (steel)", "Electric Guitar (jazz)", "Electric Guitar (clean)",
   "Electric Guitar (muted)", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
   "Acoustic Bass", "Electric Bass (finger)", "Electric Bass (pick)", "Fretless Bass",
   "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
   "Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
   "String Ensemble 1", "String Ensemble 2", "Synth Strings 1", "Synth Strings 2",
   "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit",
   "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2",
   "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet",
   "Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
   "Lead 1 (square)", "Lead 2 (sawtooth)", "Lead 3 (calliope)", "Lead 4 (chiff)",
   "Lead 5 (charang)", "Lead 6 (voice)", "Lead 7 (fifths)", "Lead 8 (bass + lead)",
   "Pad 1 (new age)", "Pad 2 (warm)", "Pad 3 (polysynth)", "Pad 4 (choir)",
   "Pad 5 (bowed)", "Pad 6 (metallic)", "Pad 7 (halo)", "Pad 8 (sweep)",
   "FX 1 (rain)", "FX 2 (soundtrack)", "FX 3 (crystal)", "FX 4 (atmosphere)",
   "FX 5 (brightness)", "FX 6 (goblins)", "FX 7 (echoes)", "FX 8 (sci-fi)",
   "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bag pipe", "Fiddle", "Shanai",
   "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
   "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot"
}
S.KITS = { ["Standard Kit"] = 0, ["Room Kit"] = 8, ["Power Kit"] = 16, ["Electronic Kit"] = 24, ["TR-808 Kit"] = 25,
   ["Jazz Kit"] = 32, ["Brush Kit"] = 40, ["Orchestra Kit"] = 48, ["SFX Kit"] = 56, ["Drums"] = 0 }

local voices = {}          -- all hired voices in order
local chanUsed = {}        -- [chan] = voice
local defaultVoice = nil

local function gmProgram(instrument)
   if type(instrument) == "number" then
      if instrument >= 1 and instrument <= 128 then return instrument - 1 end
      return -1
   end
   local sought = instrument:match("^%s*(.-)%s*$"):lower()
   for i = 1, #S.GM do
      if S.GM[i]:lower() == sought then return i - 1 end
   end
   return -1
end

function S.HIRE(instrument, name)
   local inst = tostring(instrument)
   local base = type(instrument) == "number" and ( S.GM[instrument] or inst ) or inst
   local v = { name = name or base, instrument = inst, font = 0, chan = -1, patch = 0, bank = 0,
               sound = inst, how = "default" }
   if not name then
      local k = 0
      for i = 1, #voices do if voices[i].instrument == inst then k = k + 1 end end
      if k > 0 then v.name = base .. " " .. (k + 1) end
   end
   local gm = gmProgram(instrument)
   if gm < 0 and type(instrument) == "string" then
      for kit, program in pairs(S.KITS) do
         if kit:lower() == inst:match("^%s*(.-)%s*$"):lower() then
            v.bank = 128
            v.patch = program
            break
         end
      end
   elseif gm >= 0 then
      v.patch = gm
   end
   if cresolve then
      local bank, patch = ffi.new("int[1]", v.bank), ffi.new("int[1]", v.patch)
      local how, sound = ffi.new("char[128]"), ffi.new("char[128]")
      v.font = cresolve(v.name, inst, gm, bank, patch, how, 128, sound, 128)
      v.bank, v.patch = bank[0], patch[0]
      if how[0] ~= 0 then v.how = ffi.string(how) end
      if sound[0] ~= 0 then v.sound = ffi.string(sound) end
   end
   voices[#voices + 1] = v
   return v
end

function S.voiceof(v)
   if v then return v end
   if not defaultVoice then defaultVoice = S.HIRE("Acoustic Grand Piano", "Piano") end
   return defaultVoice
end

function S.chanof(v)
   -- maps each voice to one shared channel, with drum kits on channel 10
   v = S.voiceof(v)
   if v.chan >= 0 then return v.font * 16 + v.chan end
   local chan
   if v.bank == 128 then
      chan = 9
   else
      for c = 0, 15 do
         if c ~= 9 and not chanUsed[c] then chan = c; break end
      end
      if not chan then error("no free channel for voice " .. v.name, 0) end
   end
   v.chan = chan
   chanUsed[chan] = v
   local ch = v.font * 16 + chan
   if v.bank ~= 128 and v.bank ~= 0 then emit(CONTROL, ch, 0, v.bank) end
   emit(PROGRAM, ch, v.patch, 0)
   if cvoice then cvoice(v.font, chan, v.name, v.instrument, v.sound, v.how) end
   return ch
end

function S.voices() return voices end

function S.tempo(bpm)
   S.bpm = bpm
   emit(TEMPO, 0, 0, 0, floor(60000000 / bpm + 0.5))
end

local P = {}
S.P = P

local Cycle = {}
Cycle.__index = Cycle
function P.cycle(t) return setmetatable({ v = t, i = 0 }, Cycle) end
function Cycle:next()
   local i = self.i
   self.i = i + 1
   return self.v[i % #self.v + 1]
end
function Cycle:period() return #self.v end

-- shuffled cycle, reshuffled each period
local Heap = {}
Heap.__index = Heap
function P.heap(t) return setmetatable({ v = t, o = {}, i = 0 }, Heap) end
function Heap:next()
   local n = #self.v
   if self.i % n == 0 then
      local o = {}
      for k = 1, n do o[k] = self.v[k] end
      for k = n, 2, -1 do
         local j = S.rand(1, k)
         o[k], o[j] = o[j], o[k]
      end
      self.o = o
   end
   local i = self.i % n + 1
   self.i = self.i + 1
   return self.o[i]
end
function Heap:period() return #self.v end

function P.mask(s)
   -- masks are 0-based arrays of booleans with length n
   local m = { n = #s }
   for i = 1, #s do m[i - 1] = s:sub(i, i) ~= "." end
   return m
end

function P.euclid(k, n, rot)
   local m = { n = n }
   rot = rot or 0
   for i = 0, n - 1 do
      local j = ( i + rot ) % n
      m[i] = floor(( j * k ) / n) ~= floor(( ( j + 1 ) * k ) / n)
   end
   return m
end

function P.complement(m)
   local r = { n = m.n }
   for i = 0, m.n - 1 do r[i] = not m[i] end
   return r
end

function P.rotate(m, k)
   local r = { n = m.n }
   for i = 0, m.n - 1 do r[i] = m[( i + k ) % m.n] end
   return r
end

function P.rank(m, i)
   if not m[i] then return 0 end
   local c = 0
   for k = 0, i do if m[k] then c = c + 1 end end
   return c
end

function P.onsets(m)
   local c = 0
   for k = 0, m.n - 1 do if m[k] then c = c + 1 end end
   return c
end

function P.arch(lo, hi, rise, fall)
   -- control curves over progress x in 0..1
   return function(x)
      if x < rise then return lo + ( hi - lo ) * x / rise end
      if x > 1 - fall then return lo + ( hi - lo ) * ( 1 - x ) / fall end
      return hi
   end
end

function P.line(a, b)
   return function(x) return a + ( b - a ) * x end
end

function P.sine(lo, hi, period)
   return function(t) return lo + ( hi - lo ) * ( 0.5 + 0.5 * math.sin(2 * math.pi * t / period) ) end
end

function S.swell(len, lo, hi, ch, steps)
   -- CC11 swell along a sine arch over len ticks, steps+1 values
   steps = steps or 16
   local t0 = S.now
   for i = 0, steps do
      local x = i / steps
      local v = floor(lo + math.sin(math.pi * x) * ( hi - lo ))
      if v < 0 then v = 0 elseif v > 127 then v = 127 end
      S.waituntil(t0 + floor(x * len))
      S.cc(11, v, ch)
   end
end


local function pack(...) return { n = select("#", ...), ... } end

function S.CALL(f, ...)
   local me = current
   local res
   local k = newproc(function(...) res = pack(f(...)) end, me, nil, { ... }, select("#", ...), f)
   k.onexit = function() wakeup(me) end
   schedule(k, S.now)
   block()
   if res then return unpack(res, 1, res.n) end
end

function S.import(name)
   local M = require(name)
   if not M["@inited"] then
      M["@inited"] = true
      M["@begin"]()
   end
   return M
end

function S.main(name)
   local M = require(name)
   M["@inited"] = true
   S.piece(M["@begin"])
   return M
end

function S.withpush(t)
   local p = current or root
   local old = p.env
   p.env = setmetatable(t, { __index = old })
   return old
end

function S.withpop(old)
   ( current or root ).env = old
end

function S.ENV(k) return ( current or root ).env[k] end

function S.ABS(x) return math.abs(x) end
function S.MIN(a, b) if a <= b then return a else return b end end
function S.MAX(a, b) if a >= b then return a else return b end end
function S.FLOOR(x) return floor(x) end
function S.ROUND(x) return floor(x + 0.5) end
function S.SQRT(x) return math.sqrt(x) end
function S.LN(x) return math.log(x) end
function S.EXP(x) return math.exp(x) end
function S.SIN(x) return math.sin(x) end
function S.COS(x) return math.cos(x) end
function S.ODD(i) return i % 2 == 1 end
function S.DIV(a, b) return floor(a / b) end
function S.SECONDS(r) return S.sec(r) end
function S.RAND(n) return rnext(current or root) % n end
function S.PRINT(x) print(tostring(x)) end
function S.ASSERT(b, where) if not b then error("assertion failed at " .. where, 0) end end

function S.NEWARRAY(n, v, f)
   local a = { n = n }
   if f then
      for i = 0, n - 1 do a[i] = f() end
   elseif v ~= nil then
      for i = 0, n - 1 do a[i] = v end
   end
   return a
end

function S.NOTE(p, d, v) S.note(p, v or 80, d) end
function S.CC(c, v) S.cc(c, v) end
function S.PEDAL(on) S.cc(64, on and 127 or 0) end
function S.SOFT(on) S.cc(67, on and 127 or 0) end
function S.PATCH(n) S.program(n) end
function S.BEND(v) S.bend(v) end
function S.TEMPO(b) S.tempo(b) end
function S.WAIT(d) S.wait(d) end
function S.KILL(t) S.kill(t) end
function S.EMIT(s, v) S.emit(s, v) end
function S.AWAIT(s) return S.await(s) end

-- phrase: { len = ticks, n = notes, t1, p1, d1, v1, t2, ... }, v = -1 means unset
function S.PLAY(ph)
   local st = current.env.stretch
   local t0 = S.now
   for i = 1, ph.n * 4, 4 do
      S.waituntil(t0 + floor(ph[i] * st + 0.5))
      local v = ph[i + 3]
      if v < 0 then v = 80 end
      S.note(ph[i + 1], v, ph[i + 2])
   end
   S.waituntil(t0 + floor(ph.len * st + 0.5))
end

function S.PITCHES(ph)
   local a = { n = ph.n }
   for i = 0, ph.n - 1 do a[i] = ph[i * 4 + 2] end
   return a
end

function S.NOTES(ph)
   local a = { n = ph.n }
   for i = 0, ph.n - 1 do
      local j = i * 4
      a[i] = { t = ph[j + 1], p = ph[j + 2], d = ph[j + 3], v = ph[j + 4] }
   end
   return a
end

-- stable by onset; the default length is the end of the last note
function S.MKPHRASE(a, len)
   local n = a.n
   local o = {}
   for i = 0, n - 1 do o[i + 1] = i end
   table.sort(o, function(x, y)
      local tx, ty = a[x].t, a[y].t
      if tx ~= ty then return tx < ty end
      return x < y
   end)
   local r = { n = n }
   local e = 0
   for i = 1, n do
      local x = a[o[i]]
      local j = (i - 1) * 4
      local d = x.d
      if d < 0 then d = 0 end
      r[j + 1], r[j + 2], r[j + 3], r[j + 4] = x.t, x.p, d, x.v
      if x.t + d > e then e = x.t + d end
   end
   r.len = len or e
   return r
end

local function phcopy(r, ph, off)
   local j = r.n * 4
   for i = 1, ph.n * 4, 4 do
      r[j + 1], r[j + 2], r[j + 3], r[j + 4] = ph[i] + off, ph[i + 1], ph[i + 2], ph[i + 3]
      j = j + 4
   end
   r.n = r.n + ph.n
end

function S.PHSEQ(a, b)
   local r = { len = a.len + b.len, n = 0 }
   phcopy(r, a, 0)
   phcopy(r, b, a.len)
   return r
end

function S.PHREP(a, k)
   local r = { len = 0, n = 0 }
   for i = 1, k do
      phcopy(r, a, r.len)
      r.len = r.len + a.len
   end
   return r
end

function S.PHPAR(a, b)
   local r = { len = math.max(a.len, b.len), n = 0 }
   local i, j, k = 1, 1, 0
   while i <= a.n * 4 or j <= b.n * 4 do
      local src, x
      if j > b.n * 4 or ( i <= a.n * 4 and a[i] <= b[j] ) then src, x = a, i; i = i + 4
      else src, x = b, j; j = j + 4 end
      r[k + 1], r[k + 2], r[k + 3], r[k + 4] = src[x], src[x + 1], src[x + 2], src[x + 3]
      k = k + 4
   end
   r.n = k / 4
   return r
end


function S.piece(f, ...)
   S.start(f, ...)
end

function S.run_until(t)
   while hn > 0 and heap[1].t < t do
      local e = hpop()
      if e.k == 0 then
         if not e.done then
            e.done = true
            npending = npending - 1
            S.now = e.t
            keyoff(e)
         end
      elseif e.k == 2 then
         S.now = e.t
         S.emit(S.midiin, e.v)
      elseif e.k == 3 then
         if not e.done then
            e.done = true
            npending = npending - 1
            S.now = e.t
            if sound(e.p, e.ch, e.key, e.vel, e.len, e.rs) and e.trace then e.trace() end
         end
      else
         local p = e.p
         if p.wake == e and not p.dead then
            p.wake = nil
            S.now = e.t
            current = p
            local rv = p.rv
            p.rv = nil
            local ok, err = coroutine.resume(p.co, rv)
            current = nil
            if not ok then error(debug.traceback(p.co, tostring(err)), 0) end
            if coroutine.status(p.co) == "dead" then bodydone(p) end
         end
      end
   end
   return nlive > 0 or npending > 0
end

function S.RATE()
   S.uses_input = true
   if not crate then error("no rating available", 0) end
   return crate()
end

return S


