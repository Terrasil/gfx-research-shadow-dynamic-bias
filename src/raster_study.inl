    void start_raster(std::string profile) {
        const std::string stem = "raster-" + profile;
        raster_output_ = fs::absolute(output_path(results_ / "raster", stem.c_str(), ""));
        raster_run_ = run_raster_study(std::move(profile), raster_output_);
        study_preview_ = false;
        displayed_case_.reset();
        study_mesh_.reset();
        message_.clear();
    }

    void finish_raster(std::string message) {
        raster_run_.reset();
        renderer_.use_mesh(MeshSlot::scene);
        message_ = std::move(message);
    }

    void advance_raster(const gfx::research::FrameInfo& frame) {
        try {
            if (!raster_run_.advance()) finish_raster("Raster study complete.");
        } catch (const std::exception& error) {
            finish_raster(error.what());
        }
        gfx::research::Framebuffer::bind_default();
        glViewport(0, 0, frame.width, frame.height);
        glClearColor(0.06f, 0.08f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    ExperimentRun run_raster_study(std::string profile, fs::path output) {
        const bool post = profile == "post";
        const bool surface_smoke = profile == "surface-smoke";
        const bool surface_full = profile == "surface-full";
        const bool surface_contacts = profile == "surface-contacts";
        const bool surface_perf = profile == "surface-performance";
        const bool surface = surface_smoke || surface_full || surface_contacts || surface_perf;
        const bool smoke = profile == "smoke";
        const bool paper = profile == "paper";
        if (fs::exists(output) && !fs::is_empty(output))
            throw std::runtime_error("Choose an empty raster-study output directory.");
        auto report = csv_file(output / "raster_quality.csv");
        auto timing = csv_file(output / "raster_timing.csv");
        auto manifest = csv_file(output / "raster_manifest.txt");
        const std::vector<int> scene_indices = surface_contacts ? std::vector{4,5} : (surface_smoke || surface_perf) ? std::vector{3} : std::vector{0,1,2,3};
        const std::vector<int> sizes = (surface_smoke || surface_perf) ? std::vector{256,512} : surface_contacts ? std::vector{2048} : (post || paper || surface_full) ? std::vector{1024,2048} : std::vector{smoke ? 256 : 512};
        const std::vector<int> elevations = (smoke || surface_smoke || surface_contacts || surface_perf) ? std::vector{18} : std::vector{18,38};
        const std::vector<int> warps = surface ? std::vector{0,8} : post ? std::vector{0,8,16} : smoke ? std::vector{8} : std::vector{0,8};
        const std::vector<int> radii = surface ? std::vector{0,1,2,3} : (post || paper) ? std::vector{0,1} : std::vector{0};
        const int width = surface_perf ? 1600 : (surface_full || surface_contacts) ? 640 : surface_smoke ? 320 : post ? 640 : smoke ? 192 : paper ? 1280 : 480;
        const int height = surface_perf ? 900 : (surface_full || surface_contacts) ? 360 : surface_smoke ? 180 : smoke ? 144 : paper ? 720 : 360;
        const int views = (smoke || surface_smoke || surface_perf) ? 1 : 2;
        const int samples = surface_perf ? 20 : (surface_full || surface_contacts) ? 12 : surface_smoke ? 3 : post ? 0 : smoke ? 2 : paper ? 20 : 5;
        const int jobs = static_cast<int>(std::clamp(std::thread::hardware_concurrency(),1u,8u));
        const std::size_t planned = scene_indices.size()*sizes.size()*elevations.size()*warps.size()*radii.size()*views;
        manifest << "profile=" << profile << "\nplanned=" << planned << "\nwidth=" << width << "\nheight=" << height
                 << "\nsamples=" << samples << "\nrenderer=" << gl_csv_string(GL_RENDERER)
                 << "\ngl_version=" << gl_csv_string(GL_VERSION) << "\nprimary_ray_skip=1e-6\n";
        manifest.flush();
        report << "case,scene,split,view,resolution,warp,elevation,pcf_radius,method,parameter,eligible,excluded,"
                  "lit,shadow,false_shadow,missed_shadow,contact,missed_contact\n";
        timing << "case,method,parameter,sample,gpu_ns\n";
        std::ofstream soft_report, agreement, grid_report;
        unsigned last_grid_revision=0;
        if(surface) {
            soft_report=csv_file(output/"soft_quality.csv");
            grid_report=csv_file(output/"coverage_cost.csv");
            grid_report << "revision,first_case,scene,resolution,warp,elevation,base_build_cpu_ms,compact_build_cpu_ms,buffer_upload_cpu_ms,base_bytes,additional_bytes,base_references,compact_references\n";
            agreement=csv_file(output/"adaptive_agreement.csv");
            agreement << "case,scored,mismatched,mean_absolute_error,max_absolute_error\n";
            soft_report << "case,method,parameter,scored,mae,mse,near_blocker_pixels,near_blocker_mae\n";
        }

        std::vector<Arm> arms;
        const auto add = [&arms](Method method, std::initializer_list<float> values) {
            for (float value : values) arms.push_back({static_cast<int>(method),value});
        };
        add(Method::constant,{0.000003f,0.00001f,0.00003f,0.0001f,0.0003f,0.001f});
        add(Method::slope,{0.1f,0.3f,0.5f,0.85f,1.5f});
        add(Method::receiver,{0.0000005f,0.000002f,0.00001f,0.00003f,0.0001f,0.0003f});
        add(Method::numeric,{2.0f});
        add(Method::footprint,{1.0f,2.0f,3.0f});
        add(Method::full,{1.0f,2.0f,3.0f});
        add(Method::selective,{1.0f,2.0f,3.0f});
        add(Method::dynamic,{1.0f,2.0f,3.0f});
        if (surface) {
            arms.clear();
            add(Method::constant,{0.0001f,0.003f});
            add(Method::slope,{0.5f});
            add(Method::receiver,{0.000002f});
            add(Method::numeric,{2.0f});
            add(Method::footprint,{2.0f});
            add(Method::full,{2.0f});
            add(Method::dynamic,{2.0f});
            add(Method::surface,{1.0f});
            add(Method::surface_curved,{1.0f});
            add(Method::surface_bounded,{1.0f});
            add(Method::coverage,{1.0f});
            add(Method::surface_normal,{1.0f});
            add(Method::surface_complete,{1.0f});
            add(Method::adaptive,{1.0f});
            manifest << "adaptive=fp32_interval_fp64_fallback_v034\n";
            manifest << "surface_normal_candidates=3x3\nsurface_complete=conservative_bins_fp32_reject_fp64_confirm\nsurface_complete_filter_model=anchored_rays_v033\n";
            manifest << "coverage_grid=512_unwarped_aabb_bins\ncoverage_is_geometry_control=1\n";
            manifest << "contact=first_blocker_within_0.25m\nfilter_modes=0:hard;1:pcf3x3;2:pcss;3:pcss_min_pcf\n"
                     << "pcss_angular_radius_deg=0.266\npcss_search=25_taps_stride_2_except_surface_complete_and_adaptive\npcss_filter=13_disk_taps\nsurface_complete_modes=0:hard;1:anchored_fixed9;2:angular_disk13;3:angular_disk13_min_footprint\nscene_azimuth=terrain:37;arch_valley:46;temple_steps:151\n"
                     << "reference=central_ray_binary_for_all_filters;pcss_binary_metrics_are_proxy\nsoft_reference=16_equal_area_angular_disk_rays;pcss_only\nsscs=off\n";
        }
        if (post) {
            arms.clear();
            add(Method::constant,{0.0001f,0.003f});
            add(Method::receiver,{0.000002f});
            for (auto m : {Method::numeric, Method::footprint, Method::full, Method::dynamic})
                add(m,{2.0f});
            manifest << "contact=first_blocker_within_0.25m\nsscs=16_steps_0.25m_gap_0.01_0.10m\n"
                     << "paired_rows=3\n";
        }
        manifest << "arms=" << arms.size() << "\ncompleted=0\n" << std::flush;
        co_yield (ExperimentProgress{0, planned * arms.size(), {}, {}});

        struct ElapsedQuery {
            GLuint id = 0;
            ~ElapsedQuery() { if (id) glDeleteQueries(1, &id); }
        } query;
        if (!post) glCreateQueries(GL_TIME_ELAPSED, 1, &query.id);
        auto orbit = camera_;
        std::size_t index=0;
        for (int scene : scene_indices) {
            const bool architecture=scene>=4;
            const std::string scene_name=architecture ? gallery::names[scene-4] : scene_names[scene];
            float contact_height=0.0f;
            const Bvh mesh=[&]() {
                if(architecture) return Bvh(gallery::build(scene-3));
                const auto heightmap=load_heightmap(heightmaps_/(scene_name+".pgm"));
                contact_height=static_cast<float>(heightmap.at(-77.0,72.0))+2.0f;
                return make_mesh(heightmap,true);
            }();
            renderer_.upload(mesh.triangles, MeshSlot::study);
            renderer_.use_mesh(MeshSlot::study);
            for (int w : warps) for (int n : sizes) for (int sun : elevations) for (int camera=0; camera<views; ++camera) {
                if(architecture) {
                    const bool bridge=scene==4, closeup=camera==1;
                    orbit.set_target(bridge ? (closeup? glm::vec3{3.1f,3.8f,1.9f}:glm::vec3{2.f,8.35f,0.f})
                                           : (closeup? glm::vec3{-2.f,4.24f,4.6f}:glm::vec3{0.f,5.86f,1.2f}));
                    orbit.set_yaw(bridge ? -.53f : .52f);
                    orbit.set_pitch(closeup ? .214f : bridge ? .253f : .264f);
                    orbit.set_distance(closeup ? 18.6f : bridge ? 40.5f : 33.2f);
                    orbit.set_fov(closeup ? 43.f : 47.f);
                } else if (camera == 0) set_overview_camera(orbit);
                else set_contact_camera(orbit, contact_height);
                const int elevation=architecture ? (scene==4?28:25) : sun;
                const int azimuth=architecture ? (scene==4?46:151) : 37;
                const LightSettings settings{elevation,azimuth,n,w};
                const Light light(elevation,azimuth);
                // Use the native view without the interactive panel's projection offset.
                const glm::mat4 projection=orbit.view_projection(static_cast<float>(width)/height);
                renderer_.prepare(width,height,projection,settings);
                if(surface && last_grid_revision!=renderer_.coverage_revision()) {
                    last_grid_revision=renderer_.coverage_revision();
                    const auto& c=renderer_.coverage_stats();
                    grid_report << last_grid_revision << ',' << index << ',' << scene_name << ',' << n << ',' << w << ',' << elevation << ','
                                << c.base_build_ms << ',' << c.compact_build_ms << ',' << c.upload_ms << ',' << c.original_bytes << ','
                                << c.added_bytes << ',' << c.original_references << ',' << c.compact_references << '\n';
                    grid_report.flush();
                }
                const auto receivers=renderer_.read_receivers();
                const glm::dmat4 inverse=glm::inverse(glm::dmat4(projection));
                const auto eye=orbit.position();
                const Vec origin{eye.x,eye.y,eye.z};
                std::vector<std::uint8_t> classes(receivers.size());
                std::vector<float> soft_reference(surface ? receivers.size() : 0);
                std::array<Vec,16> sun_rays{};
                if(surface) for(std::size_t k=0;k<sun_rays.size();++k) {
                    const double rad=std::sqrt((k+0.5)/sun_rays.size())*0.00464261;
                    const double phi=k*2.399963229728653;
                    sun_rays[k]=normalized(light.to_sun+light.u*(rad*std::cos(phi))+light.v*(rad*std::sin(phi)));
                }
                parallel_rows(height,jobs,[&](const int y) {
                    for (int x=0;x<width;++x) {
                        const auto i=static_cast<std::size_t>(y)*width+x;
                        const auto p=receivers[i];
                        if (p.w<2.0f) continue;
                        const glm::dvec4 clip((2.0*x+1)/width-1.0,(2.0*y+1)/height-1.0,0.0,1.0);
                        const glm::dvec4 far=inverse*clip;
                        const Vec target{far.x/far.w,far.y/far.w,far.z/far.w};
                        const Ray ray(origin,normalized(target-origin));
                        const auto hit=mesh.intersect(ray,0.25,1400.0);
                        if (hit.triangle<0) continue;
                        const Vec point=origin+ray.direction*hit.distance;
                        const auto lp=light.project(point);
                        if (std::max({std::abs(lp.x-p.x),std::abs(lp.y-p.y),std::abs(lp.z-p.z)})>5e-5) continue;
                        const auto blocker=mesh.intersect(Ray(point,light.to_sun),1e-6,depth_range,hit.triangle);
                        classes[i]=blocker.triangle<0?2:3;
                        if(surface) {
                            int blocked=0;
                            for(const auto direction:sun_rays)
                                blocked+=mesh.intersect(Ray(point,direction),1e-6,depth_range,hit.triangle).triangle>=0;
                            soft_reference[i]=float(blocked)/float(sun_rays.size());
                        }
                        if (post || surface) {
                            if (blocker.triangle>=0 && blocker.distance<=0.25) classes[i]=4;
                        } else if (blocker.triangle>=0 && mesh.triangles[hit.triangle].object==0) {
                            const auto object=mesh.triangles[blocker.triangle].object;
                            if (object>0 && boxes[object-1].horizontal_distance(point)<=2.0) classes[i]=4;
                        }
                    }
                });
                const auto eligible=std::count_if(receivers.begin(),receivers.end(),[](glm::vec4 p){return p.w>=2.0f;});
                const auto excluded=eligible-std::count_if(classes.begin(),classes.end(),[](std::uint8_t p){return p>=2;});
                if (eligible<100 || excluded*100>eligible)
                    throw std::runtime_error("Raster and BVH receivers diverge in more than 1% of eligible pixels.");
                for (int radius : radii) {
                    if (surface_smoke || surface_contacts || (surface && scene==3 && sun==18 && n==sizes.back()) || (scene==3 && w==warps.back() && n==sizes.back() && sun==18 && camera==0)) {
                        std::ofstream image(output/(surface ? "reference-case-"+std::to_string(index)+".pgm" : "reference-pcf"+std::to_string(radius)+".pgm"),std::ios::binary);
                        image << "P5\n" << width << ' ' << height << "\n4\n";
                        for (int y=height-1;y>=0;--y)
                            image.write(reinterpret_cast<const char*>(classes.data()+static_cast<std::size_t>(y)*width),width);
                        if (!image) throw std::runtime_error("Could not save raster reference mask.");
                    }
                    if (surface && radius>=2 && (surface_smoke || surface_contacts || (scene==3 && sun==18 && n==sizes.back()))) {
                        std::ofstream image(output/("soft-reference-case-"+std::to_string(index)+".pgm"),std::ios::binary);
                        image << "P5\n" << width << ' ' << height << "\n255\n";
                        for(int y=height-1;y>=0;--y) for(int x=0;x<width;++x) {
                            const auto value=static_cast<unsigned char>(std::lround(255.0*soft_reference[std::size_t(y)*width+x]));
                            image.write(reinterpret_cast<const char*>(&value),1);
                        }
                    }
                    std::vector<std::uint8_t> complete_mask, adaptive_mask;
                    for (std::size_t arm_index=0;arm_index<arms.size();++arm_index) {
                        const auto arm=arms[(arm_index+index)%arms.size()];
                        renderer_.bind_mask(arm,radius,false);
                        for (int warm=0;warm<((smoke||post)?1:6);++warm) renderer_.draw();
                        if (!post) glFinish();
                        for (int sample=0;sample<samples;++sample) {
                            glBeginQuery(GL_TIME_ELAPSED,query.id);
                            renderer_.draw();
                            glEndQuery(GL_TIME_ELAPSED);
                            GLuint64 elapsed=0;
                            glGetQueryObjectui64v(query.id,GL_QUERY_RESULT,&elapsed);
                            if (elapsed==0) throw std::runtime_error("Invalid raster-study GPU time.");
                            timing << index << ',' << method_names[arm.method] << ',' << arm.parameter << ',' << sample
                                   << ',' << elapsed << '\n';
                        }
                        const auto record=[&](const char* suffix) {
                        const auto mask=renderer_.read_mask();
                        Counts score;
                        for (std::size_t i=0;i<classes.size();++i) score.add(classes[i],mask[i]>=128);
                        report << index << ',' << scene_name << ',' << (scene==0?"calibration":"held-out") << ','
                               << (camera==0?"overview":"contact") << ',' << n << ',' << w << ',' << elevation << ','
                               << radius << ',' << method_names[arm.method] << suffix << ',' << arm.parameter << ','
                               << eligible << ',' << excluded;
                        score.write(report);
                        report << '\n';
                        };
                        record("");
                        if(surface && arm.method==int(Method::surface_complete)) complete_mask=renderer_.read_mask();
                        if(surface && arm.method==int(Method::adaptive)) adaptive_mask=renderer_.read_mask();
                        if(surface && radius>=2) {
                            const auto mask=renderer_.read_mask();
                            double abs_error=0, squared_error=0, contact_error=0;
                            std::size_t scored=0, contacts=0;
                            for(std::size_t i=0;i<classes.size();++i) if(classes[i]>=2) {
                                const double d=double(mask[i])/255.0-soft_reference[i];
                                abs_error+=std::abs(d); squared_error+=d*d; ++scored;
                                if(classes[i]==4) {contact_error+=std::abs(d); ++contacts;}
                            }
                            soft_report << index << ',' << method_names[arm.method] << ',' << arm.parameter << ',' << scored
                                << ',' << (scored?abs_error/scored:0.0) << ',' << (scored?squared_error/scored:0.0)
                                << ',' << contacts << ',' << (contacts?contact_error/contacts:0.0) << '\n';
                            soft_report.flush();
                        }
                        if (surface && (surface_smoke || surface_contacts || (scene==3 && sun==18 && n==sizes.back()))) {
                            const auto mask=renderer_.read_mask();
                            const auto name="case-"+std::to_string(index)+"-"+method_names[arm.method]+"-"+std::to_string(arm.parameter)+".pgm";
                            std::ofstream image(output/name,std::ios::binary);
                            image << "P5\n" << width << ' ' << height << "\n255\n";
                            for(int y=height-1;y>=0;--y) image.write(reinterpret_cast<const char*>(mask.data()+std::size_t(y)*width),width);
                            if(!image) throw std::runtime_error("Could not save surface-study mask.");
                        }
                        if (post && (arm.method==int(Method::constant) || arm.method==int(Method::dynamic))) {
                            renderer_.apply_contact_check(projection);
                            record("-sscs");
                        }
                        co_yield (ExperimentProgress{index * arms.size() + arm_index + 1,
                            planned * arms.size(), scene_name, method_names[arm.method]});
                    }
                    if(surface) {
                        if(complete_mask.size()!=classes.size() || adaptive_mask.size()!=classes.size())
                            throw std::runtime_error("Missing paired adaptive mask");
                        std::size_t scored=0, mismatched=0; double sum=0; int maximum=0;
                        for(std::size_t i=0;i<classes.size();++i) if(classes[i]>=2) {
                            const int d=std::abs(int(complete_mask[i])-int(adaptive_mask[i]));
                            ++scored; mismatched+=d!=0; sum+=d; maximum=std::max(maximum,d);
                        }
                        agreement << index << ',' << scored << ',' << mismatched << ','
                                  << (scored?sum/(255.0*scored):0.0) << ',' << maximum/255.0 << '\n';
                        agreement.flush();
                    }
                    report.flush(); timing.flush();
                    std::cout << "Raster bias " << ++index << '/' << planned << "  " << scene_name << '\n' << std::flush;
                }
            }
        }
        if (glGetError()!=GL_NO_ERROR || index!=planned) throw std::runtime_error("Incomplete raster-study run.");
        report.close(); timing.close();
        manifest << "completed=1\n";
    }
