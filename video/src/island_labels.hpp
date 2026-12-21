#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace video {

// Labels are compact indices for the current frame. The persistent ID is
// independent of scan order so that unrelated regions can appear or vanish.
struct IslandLabels {
	struct Region {
		int left, bottom, right, top, area = 0;
		int64_t sumX = 0, sumY = 0;
		uint16_t id = 0;
	};
	struct Match { int pixels, region, id; };
	static constexpr int capacity = 65535;
	int width = 0, height = 0, next = 1;
	bool overflow = false;
	std::vector<Region> regions;
	std::vector<uint16_t> labels, previous;
	std::vector<int> queue, touched, votes;
	std::vector<Match> matches;
	std::vector<uint8_t> claimed;

	void reset() {
		width = height = 0;
		next = 1;
		regions.clear();
		overflow = false;
	}

	// Consume a binary mask in bottom-up raster order. No recursion, even for
	// a single path that winds through the entire frame.
	void analyze(std::vector<uint8_t>& mask, int w, int h, int minimum, bool diagonals, bool track) {
		const int n = w*h;
		if (width != w || height != h || !track) {
			previous.assign(n,0);
			next = 1;
		}
		width = w;
		height = h;
		labels.assign(n,0);
		regions.clear();
		matches.clear();
		votes.resize(capacity+1);
		overflow = false;
		for (int first=0; first<n; ++first) {
			if (!mask[first]) continue;
			int x0=first%w, y0=first/w;
			Region r{x0,y0,x0,y0};
			queue.clear();
			auto visit = [&](int p) {
				if (mask[p]) {
					mask[p] = 0;
					queue.push_back(p);
				}
			};
			visit(first);
			for (size_t j=0; j<queue.size(); ++j) {
				int p=queue[j], x=p%w, y=p/w;
				r.left=std::min(r.left,x);
				r.right=std::max(r.right,x);
				r.top=std::max(r.top,y);
				r.sumX+=x;
				r.sumY+=y;
				if (x) visit(p-1);
				if (x+1<w) visit(p+1);
				for (int row : {p-w,p+w}) {
					if (row<0 || row>=n) continue;
					visit(row);
					if (diagonals && x) visit(row-1);
					if (diagonals && x+1<w) visit(row+1);
				}
			}
			r.area=int(queue.size());
			if (r.area<minimum) continue;
			if (regions.size() == capacity) { overflow=true; break; }
			int index=int(regions.size());
			regions.push_back(r);
			for (int p : queue) {
				labels[p]=uint16_t(index+1);
				int id=previous[p];
				if (id && !votes[id]++) touched.push_back(id);
			}
			for (int id : touched) {
				matches.push_back({votes[id],index,id});
				votes[id]=0;
			}
			touched.clear();
		}
		// One-to-one assignment, greatest shared area first. Resolve ties
		// deterministically, including simultaneous splits and merges.
		std::sort(matches.begin(),matches.end(),[](const Match& a,const Match& b) {
			if (a.pixels!=b.pixels) return a.pixels>b.pixels;
			if (a.region!=b.region) return a.region<b.region;
			return a.id<b.id;
		});
		claimed.assign(capacity+1,0);
		for (auto match : matches) {
			auto& region=regions[match.region];
			if (!region.id && !claimed[match.id]) {
				region.id=uint16_t(match.id);
				claimed[match.id]=1;
			}
		}
		auto advance = [&] { next = next==capacity ? 1 : next+1; };
		for (auto& r : regions) {
			if (r.id) continue;
			while (claimed[next]) advance();
			r.id=uint16_t(next);
			claimed[next]=1;
			advance();
		}
		for (int p=0; p<n; ++p)
			previous[p]=labels[p] ? regions[labels[p]-1].id : 0;
	}
};

} // namespace video
