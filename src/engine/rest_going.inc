namespace engine {

std::string LockOf(content::RenderProcessHost* process) {
  return process->GetProcessLock().ToString();
}

std::string GoingTo(content::RenderFrameHost* frame) {
  content::NavigationRequest* request =
      static_cast<content::RenderFrameHostImpl*>(frame)
          ->frame_tree_node()
          ->navigation_request();
  return request ? request->GetURL().spec() : std::string();
}

bool Moves(content::RenderFrameHost* frame) {
  return static_cast<content::RenderFrameHostImpl*>(frame)
      ->frame_tree_node()
      ->HasPendingCrossDocumentNavigation();
}

}
