#include "Navigation.h"

#include <Scene/ComponentRegistry.h>

#include <mutex>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <queue>
#include <limits>

namespace Mofai
{
    bool NavigationGrid::Resize(std::uint32_t width, std::uint32_t height, float cellSize,
        Math::Vector3 origin, std::string* error)
    {
        if (width == 0 || height == 0 || width > 4096 || height > 4096 ||
            !std::isfinite(cellSize) || cellSize <= 0.0f || !std::isfinite(origin.x) ||
            !std::isfinite(origin.y) || !std::isfinite(origin.z))
        { if (error) *error = "Navigation dimensions, cell size, or origin are invalid."; return false; }
        const std::uint64_t count = std::uint64_t(width) * height;
        if (count > 16'000'000) { if (error) *error = "Navigation grid is too large."; return false; }
        m_Width = width; m_Height = height; m_CellSize = cellSize; m_Origin = origin;
        m_Walkable.assign(static_cast<std::size_t>(count), 1);
        if (error) error->clear(); return true;
    }

    bool NavigationGrid::ToCell(Math::Vector3 p, std::uint32_t& x, std::uint32_t& y) const noexcept
    {
        if (!IsInitialized() || !std::isfinite(p.x) || !std::isfinite(p.z)) return false;
        const float fx = std::floor((p.x - m_Origin.x) / m_CellSize);
        const float fy = std::floor((p.z - m_Origin.z) / m_CellSize);
        if (fx < 0 || fy < 0 || fx >= float(m_Width) || fy >= float(m_Height)) return false;
        x = static_cast<std::uint32_t>(fx); y = static_cast<std::uint32_t>(fy); return true;
    }
    bool NavigationGrid::IsWalkable(std::uint32_t x, std::uint32_t y) const noexcept
    { return x < m_Width && y < m_Height && m_Walkable[std::size_t(y) * m_Width + x] != 0; }
    bool NavigationGrid::SetWalkable(std::uint32_t x, std::uint32_t y, bool value) noexcept
    { if (x >= m_Width || y >= m_Height) return false; m_Walkable[std::size_t(y) * m_Width + x] = value ? 1 : 0; return true; }
    Math::Vector3 NavigationGrid::GetCellCenter(std::uint32_t x, std::uint32_t y) const noexcept
    { return {m_Origin.x + (float(x) + .5f) * m_CellSize, m_Origin.y, m_Origin.z + (float(y) + .5f) * m_CellSize}; }

    bool NavigationGrid::FindPath(Math::Vector3 start, Math::Vector3 goal, std::vector<Math::Vector3>& out,
        std::string* error) const
    {
        out.clear(); std::uint32_t sx, sy, gx, gy;
        if (!ToCell(start, sx, sy) || !ToCell(goal, gx, gy) || !IsWalkable(sx,sy) || !IsWalkable(gx,gy))
        { if (error) *error = "Path endpoints must be inside walkable navigation cells."; return false; }
        const std::size_t count = m_Walkable.size(), source = std::size_t(sy)*m_Width+sx, target = std::size_t(gy)*m_Width+gx;
        const float inf = std::numeric_limits<float>::infinity();
        std::vector<float> cost(count, inf); std::vector<std::size_t> parent(count, count); std::vector<bool> closed(count);
        struct Node { float Score; std::size_t Index; bool operator>(const Node& n) const { return Score > n.Score; } };
        std::priority_queue<Node,std::vector<Node>,std::greater<>> open;
        auto heuristic = [&](std::size_t i) { const int x=int(i%m_Width), y=int(i/m_Width); return float(std::abs(x-int(gx))+std::abs(y-int(gy))); };
        cost[source]=0; open.push({heuristic(source),source});
        constexpr int dx[]{1,-1,0,0}, dy[]{0,0,1,-1};
        while (!open.empty()) {
            const auto current=open.top().Index; open.pop(); if (closed[current]) continue; closed[current]=true; if (current==target) break;
            const int x=int(current%m_Width), y=int(current/m_Width);
            for(int d=0;d<4;++d) { const int nx=x+dx[d], ny=y+dy[d]; if(nx<0||ny<0||nx>=int(m_Width)||ny>=int(m_Height)) continue;
                const auto next=std::size_t(ny)*m_Width+std::size_t(nx); if(!IsWalkable(std::uint32_t(nx),std::uint32_t(ny))||closed[next]) continue;
                const float c=cost[current]+1; if(c<cost[next]) { cost[next]=c; parent[next]=current; open.push({c+heuristic(next),next}); }
            }
        }
        if (!closed[target]) { if(error)*error="No walkable route connects these cells."; return false; }
        for(std::size_t i=target;;i=parent[i]) { out.push_back(GetCellCenter(std::uint32_t(i%m_Width),std::uint32_t(i/m_Width))); if(i==source) break; }
        std::reverse(out.begin(),out.end()); if(error)error->clear(); return true;
    }
    bool NavigationGrid::SaveToFile(const std::filesystem::path& file,std::string* error) const
    {
        if(!IsInitialized()){if(error)*error="Navigation grid is empty.";return false;}
        std::ofstream f(file,std::ios::binary|std::ios::trunc); if(!f){if(error)*error="Could not open navigation file for writing.";return false;}
        constexpr char magic[8]={'A','R','T','N','A','V','1','\0'}; f.write(magic,8); f.write(reinterpret_cast<const char*>(&m_Width),4); f.write(reinterpret_cast<const char*>(&m_Height),4); f.write(reinterpret_cast<const char*>(&m_CellSize),4); f.write(reinterpret_cast<const char*>(&m_Origin),sizeof(m_Origin)); f.write(reinterpret_cast<const char*>(m_Walkable.data()),std::streamsize(m_Walkable.size()));
        if(!f){if(error)*error="Could not write navigation data.";return false;} if(error)error->clear(); return true;
    }
    bool NavigationGrid::LoadFromFile(const std::filesystem::path& file,std::string* error)
    {
        std::ifstream f(file,std::ios::binary); char magic[8]{}; std::uint32_t w=0,h=0; float cell=0; Math::Vector3 origin{};
        if(!f){if(error)*error="Could not open navigation file.";return false;} f.read(magic,8); f.read(reinterpret_cast<char*>(&w),4); f.read(reinterpret_cast<char*>(&h),4); f.read(reinterpret_cast<char*>(&cell),4); f.read(reinterpret_cast<char*>(&origin),sizeof(origin));
        if(std::string(magic,7)!="ARTNAV1"||!Resize(w,h,cell,origin,error)) return false;
        f.read(reinterpret_cast<char*>(m_Walkable.data()),std::streamsize(m_Walkable.size())); if(!f){m_Width=m_Height=0;m_Walkable.clear();if(error)*error="Navigation file is truncated.";return false;}
        for(auto& v:m_Walkable) if(v>1){m_Width=m_Height=0;m_Walkable.clear();if(error)*error="Navigation file contains invalid cell data.";return false;}
        if(error)error->clear();return true;
    }
    void NavigationSystem::RegisterSerializers()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<NavigationAgentComponent>("NavigationAgent",1,
                [](const auto& c,ComponentWriter& w,std::string&){w.Vector3("destination",c.Destination);w.Float("speed",c.Speed);w.Bool("enabled",c.Enabled);return true;},
                [](auto& c,const ComponentReader& r,std::string& e){return r.Vector3("destination",c.Destination)&&r.Float("speed",c.Speed)&&r.Bool("enabled",c.Enabled)&&r.Finish(e);}));
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Navigation Agent",
                .Category = "Navigation",
                .Order = 10,
                .CanAdd = [](const Registry& registry, Entity entity) {
                    return registry.IsAlive(entity) && !registry.Has<NavigationAgentComponent>(entity);
                },
                .Add = [](Registry& registry, Entity entity) {
                    registry.Emplace<NavigationAgentComponent>(entity);
                },
            });
        });
    }
    void NavigationSystem::Update(Scene& scene,const NavigationGrid& grid,float dt) const
    {
        if(!grid.IsInitialized()||!std::isfinite(dt)||dt<=0)return;
        scene.GetRegistry().Each<NavigationAgentComponent,Transform>([&](Entity,const NavigationAgentComponent& a,Transform& t){
            if(!a.Enabled||a.Speed<=0||!std::isfinite(a.Speed))return; std::vector<Math::Vector3> path;
            if(!grid.FindPath(t.Position,a.Destination,path)||path.empty())return;
            auto target=path.size()>1?path[1]:path.front(); const auto d=target-t.Position; const float length=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z); const float step=a.Speed*dt;
            if(length<=step||length<1e-5f)t.Position=target;else t.Position=t.Position+d*(step/length);
        });
    }
}
