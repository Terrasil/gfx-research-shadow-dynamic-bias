    int figure_ = 0;
    void figure_camera(bool closeup) {
        const bool bridge=figure_==1;
        camera_.set_target(bridge ? (closeup? glm::vec3{3.1f,3.8f,1.9f}:glm::vec3{2.f,8.35f,0.f})
                                  : (closeup? glm::vec3{-2.f,4.24f,4.6f}:glm::vec3{0.f,5.86f,1.2f}));
        camera_.set_yaw(bridge ? -.53f : .52f);
        camera_.set_pitch(closeup ? .214f : bridge ? .253f : .264f);
        camera_.set_distance(closeup ? 18.6f : bridge ? 40.5f : 33.2f);
        camera_.set_fov(closeup ? 43.f : 47.f);
    }
    void select_figure(int index){
        if(!index){
            load_terrain(terrain_,boxes_,custom_);
            overview_camera();
            return;
        }
        renderer_.upload(gallery::build(index));
        figure_=index;
        light_={index==1?28:25,index==1?46:151,2048,8};
        radius_=0;
        view_=LiveView::shaded;
        split_=false;
        arms_=study_arms();
        figure_camera(false);
    }
    void export_figures(gfx::research::FrameInfo frame){
        frame.width=galleryWidth_;
        frame.height=galleryWidth_*9/16;
        gfx::research::Framebuffer photo;
        const gfx::research::ColorAttachmentDesc colors[]={{GL_RGBA8,GL_NEAREST,GL_NEAREST}};
        if(!photo.create(frame.width,frame.height,colors,false))throw std::runtime_error("Cannot allocate photo target");
        gfx::research::Shader contact;
        if(contactCheck_){
            using Stage=gfx::research::ShaderStage;
            const gfx::research::ShaderFile files[]={{Stage::Vertex,shaders_/"fullscreen.vert"},
                                                    {Stage::Fragment,shaders_/"contact_check.frag"}};
            if(!contact.load(files)) throw std::runtime_error("Contact check: "+contact.last_error());
        }
        const auto out=output_path(results_/"gallery",contactCheck_?"contact":"architecture","");
        auto log=csv_file(out/"frames.csv");
        log<<"scene,pose,method,parameter,width,height,elevation,azimuth,resolution,warp,pcf_radius,triangles,eye_x,eye_y,eye_z,target_x,target_y,target_z,fov_deg,eligible,matched\n";
        for(int scene:{1,2}){
            select_figure(scene);
            const Bvh geometry(gallery::build(scene));
            // The ordinary gallery retains exactly its original two poses at warp 8.
            for(int i=0;i<(contactCheck_?3:2);++i){
                const bool detail=contactCheck_ || i==1;
                light_.warp=contactCheck_?i*8:8;
                figure_camera(detail);
                const auto matrix=camera_.view_projection(float(frame.width)/frame.height);
                renderer_.prepare(frame.width,frame.height,matrix,light_);
                const auto eye=camera_.position(),target=camera_.target();
                const auto ref=gallery::trace(geometry,Light(light_.elevation,light_.azimuth),matrix,eye,
                                              frame.width,frame.height,renderer_.read_receivers(),contactCheck_);
                const std::string name=gallery::names[scene-1];
                const std::string pose=contactCheck_?"detail-w"+std::to_string(light_.warp):(detail?"detail":"wide");
                if(contactCheck_){
                    renderer_.upload_figure_mask(ref.nearBlocker);
                    renderer_.display(matrix,eye,LiveView::excluded,-1,&photo);
                    save_screenshot(out/(name+"-"+pose+"-near.png"),frame);
                }
                std::vector<Arm> arms;
                for(int m:{int(Method::reference),0,1,2,4,5,6})
                    arms.push_back({m,m==int(Method::receiver)?0.0003f:default_params[m]});
                // Apply the original ramp calibration without fitting on the detail views.
                if(contactCheck_) arms.push_back({int(Method::constant),0.003f});
                for(const auto& arm:arms){
                    const int m=arm.method;
                    const std::string label=(m==0 && arm.parameter!=default_params[0])?"constant-ramp":method_names[m];
                    if(m==int(Method::reference)){
                        renderer_.upload_figure_mask(ref.valid);
                        renderer_.display(matrix,eye,LiveView::excluded,-1,&photo);
                        save_screenshot(out/(name+"-"+pose+"-excluded.png"),frame);
                        renderer_.upload_figure_mask(ref.shadow);
                    }else renderer_.render_mask({arm,arm},radius_,LiveView::shaded,-1);
                    auto record=[&](const std::string& tag){
                        const auto stem=name+"-"+pose+"-"+tag;
                        for(auto v:{LiveView::shaded,LiveView::visibility}){
                            renderer_.display(matrix,eye,v,-1,&photo);
                            save_screenshot(out/(stem+(v==LiveView::shaded?"-shaded.png":"-visibility.png")),frame);
                        }
                        log<<name<<','<<pose<<','<<tag<<','<<arm.parameter<<','<<frame.width<<','<<frame.height
                           <<','<<light_.elevation<<','<<light_.azimuth<<','<<light_.resolution<<','<<light_.warp<<','<<radius_
                           <<','<<renderer_.triangle_count()<<','<<eye.x<<','<<eye.y<<','<<eye.z<<','<<target.x<<','<<target.y
                           <<','<<target.z<<','<<camera_.fov()<<','<<ref.eligible<<','<<ref.matched<<'\n';
                    };
                    record(label);
                    if(contactCheck_ && (m==int(Method::full) || m==int(Method::constant))){
                        renderer_.apply_contact_check(matrix,contact);
                        record(label+"-sscs");
                    }
                }
            }
        }
        gfx::research::Framebuffer::bind_default();
        std::cout<<"Gallery: "<<path_utf8(out)<<'\n';
    }
