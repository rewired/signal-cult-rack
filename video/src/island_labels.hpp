#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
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
	std::vector<uint16_t> labels, previousLabels, previousIds;

	uint16_t idAt(size_t pixel) const {
		const auto label=labels[pixel];
		return label ? regions[label-1].id : 0;
	}
	struct Run { int left, end, y; };
	std::vector<Run> queue;
	std::vector<int> touched, votes;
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
		// Reuse the last uploaded label image. Translate only overlapping
		// components to persistent IDs, never the entire image.
		const bool overlap = track && width==w && height==h && !regions.empty();
		if (overlap) {
			previousLabels.swap(labels);
			previousIds.resize(regions.size()+1);
			for (size_t i=0; i<regions.size(); ++i)
				previousIds[i+1]=regions[i].id;
		}
		if (!track || width!=w || height!=h) next=1;
		width = w;
		height = h;
		labels.assign(n,0);
		regions.clear();
		matches.clear();
		votes.resize(capacity+1);
		overflow = false;
		// Skip empty spans, including runs already consumed by the flood fill.
		auto nonzero = [](const uint8_t* data, int i, int end) {
			while (end-i >= 8) {
				uint64_t word;
				std::memcpy(&word, data+i, sizeof(word));
				if (word) break;
				i += 8;
			}
			while (i<end && !data[i]) ++i;
			return i;
		};
		for (int first=0; first<n; ++first) {
			first=nonzero(mask.data(),first,n);
			if (first==n) break;
			int x0=first%w, y0=first/w;
			Region r{x0,y0,x0,y0};
			queue.clear();
			// Claim an entire horizontal run at discovery. Adjacent runs can
			// extend past the parent on either side, including on the row above.
			auto visit = [&](int x, int y) {
				auto* row = mask.data() + y*w;
				int left=x, end=x+1;
				while (left>0 && row[left-1]) --left;
				while (end<w && row[end]) ++end;
				std::fill(row+left, row+end, 0);
				queue.push_back({left,end,y});
				const int count=end-left;
				r.area+=count;
				r.left=std::min(r.left,left);
				r.right=std::max(r.right,end-1);
				r.top=std::max(r.top,y);
				r.sumX+=int64_t(left+end-1)*count/2;
				r.sumY+=int64_t(count)*y;
				return end;
			};
			visit(x0,y0);
			for (size_t j=0; j<queue.size(); ++j) {
				// Copy before visit() can grow the queue.
				const Run run=queue[j];
				const int limit=std::min(w,run.end+int(diagonals));
				for (int y : {run.y-1,run.y+1}) {
					if (y<0 || y>=h) continue;
					int x=std::max(0,run.left-int(diagonals));
					while (x<limit) {
						x=nonzero(mask.data()+y*w,x,limit);
						if (x<limit) x=visit(x,y);
					}
				}
			}
			if (r.area<minimum) continue;
			if (regions.size() == capacity) { overflow=true; break; }
			int index=int(regions.size());
			regions.push_back(r);
			for (auto run : queue) {
				const int start=run.y*w+run.left, end=run.y*w+run.end;
				std::fill(labels.begin()+start,labels.begin()+end,uint16_t(index+1));
				if (!overlap) continue;
				// Adjacent pixels often belong to the same previous region.
				// Count the whole span with one vote update.
				for (int p=start; p<end;) {
					const int begin=p;
					const auto label=previousLabels[p++];
					while (p<end && previousLabels[p]==label) ++p;
					if (!label) continue;
					const auto id=previousIds[label];
					if (!votes[id]) touched.push_back(id);
					votes[id]+=p-begin;
				}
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
	}
};

} // namespace video
